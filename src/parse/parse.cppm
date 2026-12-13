// ycxx.parse: the per-item queries of docs/design/ast.md §3.6 and query-engine.md §B1.3, over one
// region's items (#18):
// - `item_sema(item)` parses and analyses an item's declaration part: an `ItemSema` whose
//   `decls` are in the order of the skeleton's declared names, so `decls[ord]` is the record of
//   `DeclId{item, ord}`;
// - `decl_sema(d)` is `item_sema(d.item).decls[d.ord]`;
// - `analyze_body(item)` parses and analyses a function body: a `BodySema` whose first locals
//   are the parameters.
//
// Until contextual queries exist (#16), `Program` plays the engine: it memoizes each cell for one
// translation unit, and answers sema's questions (`visible_decls` at an item's prefix) from the
// skeletons. Each function below keeps the signature it will have as a query, with `Program` in
// place of the context; diagnostics are values held per cell.
export module ycxx.parse;

import std;
import ycxx.ast;
import ycxx.engine;
import ycxx.pp;
import ycxx.items;
import ycxx.ir;
import ycxx.irgen;
import ycxx.interp;
import ycxx.sema;
export import :parser;

export namespace ycxx::parse {

using ast::DeclId;
using ast::EntityId;
using ast::ItemId;
using items::ItemKind;
using sema::ConstId;

// The parser skips attributes whose layout semantics we do not implement. Find those
// that could change a record or field even though its computed offsets look natural.
enum class LayoutAttributes { affecting_layout, leading_affecting_layout, trailing_definition, any };

bool layout_attribute(const pp::Region& region, u32 begin, u32 end, LayoutAttributes mode = LayoutAttributes::affecting_layout,
                      std::span<const std::pair<u32, u32>> applied = {},
                      std::string_view standard_attribute = {}, bool applied_overlap = false);

bool layout_may_be_packed(const pp::Region& region, u32 begin, u32 end) {
  const auto& ranges = region.possibly_packed;
  auto pack = std::ranges::upper_bound(ranges, begin, {}, [](const auto& range) { return range.second; });
  return pack != ranges.end() && pack->first < end;
}

bool record_layout_attribute(const pp::Region& region, const items::Item& item, std::span<const std::pair<u32, u32>> applied,
                             bool applied_overlap = false) {
  using enum LayoutAttributes;
  // An enum-head's attributes and those right after its closing brace apply to the enumeration.
  if (item.kind != ItemKind::class_def && item.kind != ItemKind::enum_def)
    return layout_attribute(region, item.begin, item.end, affecting_layout, applied, {}, applied_overlap);
  return layout_attribute(region, item.begin, item.brace_begin, affecting_layout, applied) ||
         layout_attribute(region, item.brace_end, item.end, leading_affecting_layout, applied);
}

bool member_has_overlap(const ast::Interners& in, const ast::DeclSema& declaration) {
  return declaration.kind == ast::DeclKind::data_member &&
         std::ranges::any_of(in.seqs.elements(declaration.attributes), [&](NodeId attribute) {
           return in.names.spelling(in.ast.get<ast::Attribute>(attribute).name) == "no_unique_address";
         });
}

// The record of a declaration that failed to be declared; its diagnostic says why.
ast::DeclSema invalid_decl() {
  ast::DeclSema d{};
  d.entity = EntityId::none;
  d.constraint = ast::NodeId::none;
  d.constraints = ast::ConstId::none;
  d.contracts = ast::NodeId::none;
  return d;
}

// A cell's value and its diagnostics.
template <class V>
struct Result {
  V value{};
  std::vector<engine::Diagnostic> diags;
  std::vector<sema::Demand> demands;  // in program order (query-engine.md §B1.4)
};

// A unit's items as a Program reads them (#947): every item it reads is recorded in `reads`, for
// the trace of what a group's analysis depended on.
class ItemsView {
 public:
  explicit ItemsView(const items::Items& its) : its_(&its) {}
  ItemsView(const ItemsView&) = delete;
  struct List {
    const ItemsView* view;
    const items::Item& operator[](std::size_t k) const {
      if (view->reads) (*view->reads)[k] = 1;
      return view->its_->items[k];
    }
    std::size_t size() const { return view->its_->items.size(); }
  };
  const List items{this};
  const items::Items& unlogged() const { return *its_; }
  std::vector<std::uint8_t>* reads = nullptr;  // by item: read

 private:
  const items::Items* its_;
};

class Program {
public:
  struct Index;
  struct ModuleExport {
    std::string scope;
    ast::NameId name;
    ast::DeclSema declaration;
    bool inline_namespace = false;
    // Source projections keep their own enclosing inline namespaces across re-exports.
    std::vector<std::string> inline_scopes{};
  };
  struct SourceImport {
    u32 item;
    std::span<const ModuleExport> exports;
    bool cyclic = false;
    std::optional<ast::NameId> namespace_conflict{};
  };
  // The source configuration supplies the instantiation limit and language modes.
  // `index`, when given, is `make_index` of the same world, region and items, shared (#947).
  Program(sema::World& w, const pp::Region& r, const items::Items& its, const pp::Config& config = {},
          std::shared_ptr<const Index> index = nullptr, std::span<const SourceImport> imports = {})
      : instantiation_limit(config.template_depth), exceptions_enabled_(config.exceptions_enabled),
        rtti_enabled_(config.rtti_enabled), threadsafe_statics_(config.threadsafe_statics),
        compatibility_(config.compatibility), w_(&w), r_(&r),
        view_(its), items_(&view_), ix_(index ? std::move(index) : make_index(w, r, its)), source_imports_(imports) {
    w.install_builtin_classes(classes_);
    may_have_virtual_layouts_ = classes_.has_virtual_layouts() || ix_->says_virtual;
    for (const auto& source : source_imports_)
      for (const auto& entry : source.exports) {
        namespace_entity(entry.scope);
        if (entry.declaration.kind != ast::DeclKind::namespace_) continue;
        const std::string name(w.ins.names.spelling(entry.name));
        const std::string path = entry.scope.empty() ? name : entry.scope + "::" + name;
        namespace_entity(path);
        auto [definition, first] = imported_namespace_definitions_.try_emplace(path, source.item);
        if (!first) definition->second = std::min(definition->second, source.item);
        if (compatibility_ == ast::Compatibility::clang)
          clang_namespaces_[path].introduce(entry.inline_namespace, source.item);
        if (!entry.inline_namespace) continue;
        if (!imported_inline_namespaces_) imported_inline_namespaces_.emplace(ix_->inline_namespaces);
        auto& children = (*imported_inline_namespaces_)[entry.scope];
        const auto child = std::ranges::find(children, path, &InlineNamespace::path);
        if (child == children.end()) children.push_back({path, source.item});
        else child->item = std::min(child->item, source.item);
      }
    // In the common case the original path index is sufficient. Allocate separate views
    // only when multiple branches can be reached somewhere in this translation unit.
    const bool split_namespaces = std::ranges::any_of(clang_namespaces_, [&](const auto& entry) {
      const auto& [path, imported] = entry;
      if (imported.ordinary != items::none && imported.inlined != items::none) return true;
      const auto local = ix_->first_definitions.find(path);
      if (local == ix_->first_definitions.end() || local->second >= std::min(imported.ordinary, imported.inlined))
        return false;
      return ix_->written_inline.contains({local->second, path}) != (imported.inlined != items::none);
    });
    if (!split_namespaces) clang_namespaces_.clear();
    if (split_namespaces) {
      for (const auto& [item, scopes] : ix_->name_scopes) {
        const auto& names = its.items[item].names;
        for (std::size_t i = 0, count = std::min(scopes.size(), names.size()); i < count; ++i) {
          const std::string& parent = scopes[i].first;
          const std::string path = parent.empty() ? names[i].name : parent + "::" + names[i].name;
          auto found = clang_namespaces_.find(path);
          if (found == clang_namespaces_.end()) continue;
          auto& ns = found->second;
          const bool written_inline = ix_->written_inline.contains({item, path});
          const bool is_inline = ns.inlined < item
              ? ns.ordinary >= item || written_inline
              : ns.ordinary >= item && written_inline;
          clang_local_namespaces_.emplace(std::pair{item, path}, is_inline);
          ns.introduce(is_inline, item);
        }
      }
    }
  }

  const SourceImport* source_import(u32 item) const {
    const auto found = std::ranges::find(source_imports_, item, &SourceImport::item);
    return found == source_imports_.end() ? nullptr : &*found;
  }
  bool has_imported_definition(EntityId entity, u32 item) const {
    for (const auto& source : source_imports_) {
      if (source.item >= item) break;
      if (std::ranges::any_of(source.exports, [&](const ModuleExport& entry) {
            return entry.declaration.entity == entity && (entry.declaration.flags & sema::decl_flag::definition);
          }))
        return true;
    }
    return false;
  }
  std::span<const SourceImport> source_imports() const { return source_imports_; }

  // ------------------------------------------------------------ namespaces ([basic.namespace])
  //
  // A namespace is named by its path, `a::b`, the global one by "". Each item belongs to the
  // namespace whose definition encloses it (`ns_of`), and, for lookup, also to each namespace
  // that encloses that one through inline and unnamed namespaces only, the outermost of which is
  // `eff_ns`: their members are found in the enclosing namespace ([namespace.def.general]/7,
  // [namespace.unnamed]). Inline-ness belongs to the namespace, not to a definition: an extension
  // without `inline` of an inline namespace is still inline ([namespace.def.general]/7).

  const std::string& ns_of(u32 k) const { return ns_of_[k]; }
  bool in_class(u32 k) const { return in_class_[k]; }
  // The entity of namespace `path`, none for the global one.
  EntityId namespace_entity(const std::string& path) {
    if (path.empty()) return EntityId::none;
    if (auto it = ns_entities_.find(path); it != ns_entities_.end()) return it->second;
    auto cut = path.rfind("::");
    std::string parent = cut == std::string::npos ? "" : path.substr(0, cut);
    std::string name = cut == std::string::npos ? path : path.substr(cut + 2);
    sema::EntityRec r{sema::EntityKind::namespace_, w_->ins.names.intern(name), {}, LangLinkage::cxx,
                      ast::Linkage::external, {}, namespace_entity(parent)};
    // Each unit's unnamed namespace is its own ([namespace.unnamed]): named by the unit's main file.
    if (name == "(anonymous)") r.head = ast::seed("ycxx.sema.unnamed-namespace:" + r_->files.at(0));
    EntityId e = w_->entities.entity(std::move(r));
    ns_entities_[path] = e;
    ns_paths_[std::to_underlying(e)] = path;
    return e;
  }
  std::string namespace_path(EntityId e) const {
    if (e == EntityId::none) return "";
    auto it = ns_paths_.find(std::to_underlying(e));
    return it == ns_paths_.end() ? "" : it->second;
  }
  bool is_namespace(EntityId e) const { return e == EntityId::none || ns_paths_.contains(std::to_underlying(e)); }
  // Clang distinguishes conflicting namespace bindings that have the same written path. A
  // lookup view records which branch was selected without changing the original owned symbols.
  EntityId namespace_lookup_entity(const std::string& path, std::span<const std::string> inline_scopes);
  EntityId local_namespace_lookup_entity(const std::string& path, u32 item);
  const std::vector<std::string>* namespace_lookup_profile(EntityId entity) const {
    const auto view = namespace_lookup_profiles_.find(entity);
    return view == namespace_lookup_profiles_.end() ? nullptr : &view->second;
  }
  // The scope of the outermost class enclosing class `cls` ([class.nest]), through ordinary
  // classes only: a namespace for a class at namespace scope or nested in one (#306).
  EntityId outermost_class_scope(EntityId cls) const {
    EntityId scope = w_->entities.rec(cls).scope;
    while (scope != EntityId::none && w_->entities.rec(scope).kind == sema::EntityKind::class_ &&
           w_->entities.rec(scope).templ == EntityId::none)
      scope = w_->entities.rec(scope).scope;
    return scope;
  }
  // Whether `path` is inside an unnamed namespace, whose members have internal linkage
  // ([basic.link]/4).
  static bool unnamed(const std::string& path) { return path.find("(anonymous)") != std::string::npos; }

  // A using-directive at namespace scope ([namespace.udir]) or a namespace alias
  // ([namespace.alias]): where it is, and the namespace it names once resolved.
  struct Directive {
    u32 item;
    std::string at;
    std::optional<NameId> alias;  // an alias's name; none for a using-directive
    std::optional<EntityId> target;
  };
  struct InlineNamespace { std::string path; u32 item; };
  // What every Program over one unit's items shares (#947): facts of the items and tokens alone,
  // made once, so a Program that analyses one group of items costs what the group does.
  struct Index {
    Index() = default;
    Index(const Index&) = delete;  // its views and `name_scoped` point into itself
    Index& operator=(const Index&) = delete;
    std::vector<ItemId> ids;
    std::unordered_map<u32, u32> index;  // by ItemId: its item
    // By declared name: (item, index in its names), in order; a lookup visits only its own name's.
    std::unordered_map<std::string_view, std::vector<std::pair<u32, u32>>> by_name;
    std::vector<std::string> ns_of, eff_ns;  // by item
    std::vector<ast::GnuVisibility> namespace_visibility;  // by item: its enclosing namespaces' attribute
    // A namespace definition's components' namespaces, as declared and for lookup, by name
    // (`namespace a::b` declares `a` in the enclosing namespace and `b` in `a`).
    std::map<u32, std::vector<std::pair<std::string, std::string>>> name_scopes;
    std::vector<std::string> inner_of;  // by namespace definition item: the namespace
    std::vector<bool> in_class;         // by item
    std::map<std::string, std::vector<InlineNamespace>> inline_namespaces;  // by enclosing namespace
    std::map<std::string, std::vector<InlineNamespace>> unnamed_namespaces;  // implicit using-directives
    std::map<std::string, u32> first_definitions;  // by named namespace: the item that first defines it
    std::set<std::pair<u32, std::string>> written_inline;
    std::vector<Directive> directives;  // their targets unresolved
    bool says_virtual = false;          // the unit's tokens hold `virtual`
    std::vector<bool> qualified;        // by item: its first declarator's name is qualified
    // By item: its `name_scopes`, or none (`name_ns` asks for every declaration lookup visits).
    std::vector<const std::vector<std::pair<std::string, std::string>>*> name_scoped;
    std::vector<u32> specializations;   // the items outside classes that declare specializations
    // `specializations` by each plain identifier they declare, in item order; those that declare
    // none (an operator, a destructor, a universal-character-name) are in `unnamed_specializations`.
    // A question about one entity reads only those that can specialize it (#1704).
    std::unordered_map<std::string_view, std::vector<u32>> specializations_by_name;
    std::vector<u32> unnamed_specializations;
    // `by_name` by (name, namespace): as declared (`name_ns`), for lookup (`name_eff_ns`), and the
    // item's (`ns_of`); and the qualified declarations, by name. For answering questions (`answer`).
    using Scoped = std::map<std::pair<std::string_view, std::string_view>, std::vector<std::pair<u32, u32>>>;
    Scoped by_scope, by_lookup_scope, by_item_scope;
    // What `Probe::declared_in` keeps: `by_scope` and `by_lookup_scope` together, in item order.
    Scoped by_visible_scope;
    std::map<std::string_view, std::vector<std::pair<u32, u32>>> qualified_by_name;
    u32 global_fragment = items::none;
    u32 global_fragment_text = items::none;
    u32 module_declaration = items::none;
    u32 first_non_import = items::none;
    bool interface_unit = false;
    std::string module_name;
    std::string module_partition;
  };
  // Each item's namespace, from the namespace definitions that enclose it; and the using-
  // directives and aliases at namespace scope, whose targets are resolved when their items are
  // analysed.
  static std::shared_ptr<const Index> make_index(sema::World& w, const pp::Region& r, const items::Items& items) {
    auto out = std::make_shared<Index>();
    Index& x = *out;
    for (const items::Item& it : items.items) {
      ItemId id = w.ins.items.add<ItemId>(it.id);
      x.ids.push_back(id);
      x.index.emplace(std::to_underlying(id), static_cast<u32>(x.ids.size() - 1));
    }
    for (u32 j = 0; j < items.items.size(); ++j)
      for (u32 k = 0; k < items.items[j].names.size(); ++k)
        if (!items.items[j].names[k].name.empty()) x.by_name[items.items[j].names[k].name].push_back({j, k});
    x.says_virtual = std::ranges::contains(r.tokens, lex::Tk::kw_virtual, &lex::Tok::kind);
    for (const items::Item& it : items.items) x.qualified.push_back(it.qualifier_begin < it.qualifier_end);
    const auto& its = items.items;
    x.ns_of.assign(its.size(), "");
    x.eff_ns.assign(its.size(), "");
    x.in_class.assign(its.size(), false);
    x.inner_of.assign(its.size(), "");
    x.namespace_visibility.assign(its.size(), ast::GnuVisibility::none);
    for (u32 k = 0; k < its.size(); ++k) {  // preorder: a parent comes first
      u32 p = its[k].parent;
      if (p != items::none) {
        x.in_class[k] = x.in_class[p] || its[p].kind == ItemKind::class_def || its[p].kind == ItemKind::enum_def;
        bool ns = its[p].kind == ItemKind::namespace_def;
        x.ns_of[k] = ns ? x.inner_of[p] : x.ns_of[p];
        x.namespace_visibility[k] = x.namespace_visibility[p];
      }
      // A local type's names are in a level of its own, inside its function's namespace. No lookup
      // outside its block finds them by name; lookup from the item reaches the namespace past it.
      if (its[k].local_owner != items::none) {
        x.in_class[k] = false;
        // Named by its id, not its position: an edit elsewhere changes no item's level.
        const std::string level = std::format("(local {:016x}{:016x})", its[k].id.hi, its[k].id.lo);
        x.ns_of[k] = x.ns_of[p].empty() ? level : x.ns_of[p] + "::" + level;
      }
      if (its[k].kind != ItemKind::namespace_def) continue;
      // The identifiers of `namespace a::inline b`, or none for an unnamed one; `inline` before
      // a component makes it transparent to lookup ([namespace.def]/7). Component i is declared
      // in the namespace the ones before it name.
      std::vector<std::pair<std::string, bool>> names;
      bool is_inline = false;
      bool after_namespace = false;
      DeclAttributes attributes;
      for (u32 t = its[k].declaration_begin(); t < its[k].brace_begin; ++t) {
        // Past attributes, `[[…]]` and `__attribute__((…))`.
        if (r.tokens[t].kind == lex::Tk::l_square || r.tokens[t].kind == lex::Tk::l_paren) {
          const u32 begin = t;
          const bool scoped = r.tokens[t].kind == lex::Tk::l_square;
          int depth = 0;
          for (; t < its[k].brace_begin; ++t) {
            lex::Tk x = r.tokens[t].kind;
            depth += (x == lex::Tk::l_square || x == lex::Tk::l_paren) - (x == lex::Tk::r_square || x == lex::Tk::r_paren);
            if (depth == 0) break;
          }
          if (after_namespace && depth == 0 &&
              (scoped || (begin > its[k].begin && r.tokens[begin - 1].kind == lex::Tk::identifier &&
                          r.name(r.tokens[begin - 1]) == "__attribute__")))
            Parser::read_decl_attributes(&attributes, r, begin, t + 1, scoped);
          continue;
        }
        if (r.tokens[t].kind == lex::Tk::identifier && t + 1 < its[k].brace_begin && r.tokens[t + 1].kind == lex::Tk::l_paren)
          continue;  // `__attribute__`, whose parentheses come next
        if (r.tokens[t].kind == lex::Tk::kw_namespace) after_namespace = true;
        if (r.tokens[t].kind == lex::Tk::kw_inline) is_inline = true;
        if (r.tokens[t].kind == lex::Tk::identifier) {
          names.push_back({std::string(r.name(r.tokens[t])), is_inline});
          is_inline = false;
        }
      }
      if (attributes.visibility != ast::GnuVisibility::none) x.namespace_visibility[k] = attributes.visibility;
      bool anonymous = names.empty();
      if (anonymous) names.push_back({"(anonymous)", true});
      x.inner_of[k] = x.ns_of[k];
      for (const auto& [n, inl] : names) {
        const std::string parent = x.inner_of[k];
        if (!anonymous) x.name_scopes[k].push_back({parent, ""});  // its lookup scope is set below
        x.inner_of[k] += (x.inner_of[k].empty() ? "" : "::") + n;
        if (!anonymous) {
          x.first_definitions.try_emplace(x.inner_of[k], k);
          if (inl) x.written_inline.emplace(k, x.inner_of[k]);
        }
        // An unnamed namespace is transparent to ordinary lookup even without `inline`.
        // Only explicitly inline namespaces form the set used by ADL.
        if (anonymous ? is_inline : inl) {
          auto& children = x.inline_namespaces[parent];
          if (!std::ranges::contains(children, x.inner_of[k], &InlineNamespace::path))
            children.push_back({x.inner_of[k], k});
        } else if (anonymous) {
          auto& children = x.unnamed_namespaces[parent];
          if (!std::ranges::contains(children, x.inner_of[k], &InlineNamespace::path))
            children.push_back({x.inner_of[k], k});
        }
      }
    }
    // Once every namespace's inline-ness is known: an item's lookup scope is its namespace with the
    // inline and unnamed namespaces it is directly in dropped.
    auto home = [&](std::string path) {
      while (!path.empty()) {
        const std::string parent = parent_of(path);
        auto children = x.inline_namespaces.find(parent);
        if (!path.ends_with("(anonymous)") &&
            (children == x.inline_namespaces.end() || !std::ranges::contains(children->second, path, &InlineNamespace::path)))
          break;
        path = parent;
      }
      return path;
    };
    for (u32 k = 0; k < its.size(); ++k) x.eff_ns[k] = home(x.ns_of[k]);
    for (u32 k : items.top) {
      const auto directive = its[k].kind == ItemKind::module_directive
          ? items::module_directive(r, its[k].declaration_begin()) : std::nullopt;
      if (x.module_declaration != items::none && x.first_non_import == items::none &&
          (!directive || directive->kind != items::ModuleDirectiveKind::import))
        x.first_non_import = k;
      if (!directive) continue;
      if (directive->kind == items::ModuleDirectiveKind::global_fragment && k == items.top.front())
        x.global_fragment = k;
      if (directive->kind != items::ModuleDirectiveKind::declaration || x.module_declaration != items::none) continue;
      x.module_declaration = k;
      x.interface_unit = directive->exported;
      const auto colon = directive->name.find(':');
      x.module_name = directive->name.substr(0, colon);
      if (colon != std::string::npos) x.module_partition = directive->name.substr(colon + 1);
    }
    if (x.global_fragment != items::none && x.module_declaration != items::none)
      for (u32 k : items.top) {
        if (k >= x.module_declaration) break;
        if (k > x.global_fragment && r.site(its[k].begin).file == 0) {
          x.global_fragment_text = k;
          break;
        }
      }
    for (auto& [k, scopes] : x.name_scopes)
      for (auto& [ns, eff] : scopes) eff = home(ns);
    for (u32 k = 0; k < its.size(); ++k) {
      if (x.in_class[k] || its[k].kind != ItemKind::declaration) continue;
      const u32 begin = its[k].declaration_begin();
      if (begin + 1 >= its[k].end) continue;
      lex::Tk a = r.tokens[begin].kind;
      lex::Tk b = r.tokens[begin + 1].kind;
      if (a == lex::Tk::kw_using && b == lex::Tk::kw_namespace) x.directives.push_back({k, x.ns_of[k], std::nullopt, std::nullopt});
      if (a == lex::Tk::kw_namespace && b == lex::Tk::identifier)
        x.directives.push_back({k, x.ns_of[k], w.ins.names.intern(r.name(r.tokens[begin + 1])), std::nullopt});
    }
    x.name_scoped.assign(items.items.size(), nullptr);
    for (const auto& [k, scopes] : x.name_scopes) x.name_scoped[k] = &scopes;
    for (const auto& [name, entries] : x.by_name)
      for (auto [j, k] : entries) {
        const std::string& ns = name_ns(x, j, k);
        x.by_scope[{name, ns}].push_back({j, k});
        // Each namespace from its lookup scope to its own, exclusive: prefixes of `ns`.
        for (std::size_t n = name_eff_ns(x, j, k).size(); n < ns.size(); n = ns.find("::", n == 0 ? 0 : n + 2))
          x.by_lookup_scope[{name, std::string_view(ns).substr(0, n)}].push_back({j, k});
        x.by_item_scope[{name, x.ns_of[j]}].push_back({j, k});
        if (x.qualified[j]) x.qualified_by_name[name].push_back({j, k});
      }
    x.by_visible_scope = x.by_scope;
    for (const auto& [key, entries] : x.by_lookup_scope) x.by_visible_scope[key].append_range(entries);
    for (auto& [key, entries] : x.by_visible_scope) {
      std::ranges::sort(entries);
      entries.erase(std::ranges::unique(entries).begin(), entries.end());
    }
    for (u32 k = 0; k < items.items.size(); ++k) {
      const items::Item& it = items.items[k];
      if (!x.in_class[k] && (it.specialization || it.explicit_instantiation || std::ranges::any_of(it.names, [](const items::DeclName& n) {
                               return (n.flags & items::name_flag::specialization) != 0;
                             }))) {
        x.specializations.push_back(k);
        bool named = false;
        for (const items::DeclName& n : it.names)
          if (plain_identifier(n.name)) {
            std::vector<u32>& bucket = x.specializations_by_name[n.name];
            if (bucket.empty() || bucket.back() != k) bucket.push_back(k);
            named = true;
          }
        if (!named) x.unnamed_specializations.push_back(k);
      }
    }
    return out;
  }
  // An ASCII identifier: an entity named by one is declared under the same spelling.
  static bool plain_identifier(std::string_view name) {
    return !name.empty() && !(name[0] >= '0' && name[0] <= '9') && std::ranges::all_of(name, [](char c) {
      return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
    });
  }
  void set_directive_target(u32 item, EntityId target) {
    for (Directive& d : directives_)
      if (d.item == item) d.target = target;
  }

  sema::World& world() { return *w_; }
  const pp::Region& region() const { return *r_; }
  bool exceptions_enabled() const { return exceptions_enabled_; }
  bool rtti_enabled() const { return rtti_enabled_; }
  bool threadsafe_statics() const { return threadsafe_statics_; }
  ast::Compatibility compatibility() const { return compatibility_; }
  const ItemsView& items() const { return *items_; }
  // Records the items this Program reads into `reads` (#947).
  void record_reads(std::vector<std::uint8_t>* reads) {
    if (reads) reads->assign(items_->items.size(), 0);
    view_.reads = reads;
  }
  ItemId id(u32 item) const { return ids_[item]; }
  u32 index(ItemId id) const { return index_.at(std::to_underlying(id)); }

  const Result<ast::ItemSema>& item_sema(u32 item);
  std::optional<ast::DeclSema> decl_sema(DeclId d);
  std::optional<ast::DeclSema> friend_decl(const ast::MemberRec& f);
  // The declaration the first class template specialization made of function template `f`
  // it befriends without defining it ([temp.friend]/1), if it does (#1765).
  std::optional<ast::DeclSema> befriended_template_decl(EntityId f);
  std::optional<ast::DeclSema> class_friend(EntityId f);
  bool unresolved_special_member_exception(EntityId entity) const {
    const auto resolved = special_member_exception_types_.find(entity);
    return (resolved != special_member_exception_types_.end() && !resolved->second) ||
           special_member_exception_tokens_.contains(entity);
  }
  ast::DeclSema completed_declaration(ast::DeclSema decl) const {
    if (auto found = special_member_exception_types_.find(decl.entity);
        found != special_member_exception_types_.end() && found->second)
      decl.type = *found->second;
    if (auto found = defaulted_comparisons_.find(decl.entity); found != defaulted_comparisons_.end()) {
      decl.type = found->second.type;
      if (found->second.deleted) decl.flags |= sema::decl_flag::deleted;
    }
    return decl;
  }
  const Result<ast::BodySema>& analyze_body(u32 item);

  bool defaulted_body(u32 item) const {
    const auto& it = items_->items[item];
    return it.body_end - it.body_begin == 3 &&
           r_->tokens[it.body_begin].kind == lex::Tk::equal &&
           r_->tokens[it.body_begin + 1].kind == lex::Tk::kw_default &&
           r_->tokens[it.body_begin + 2].kind == lex::Tk::semi;
  }
  // `= default` on a declaration of `operator==` or `operator<=>` ([class.compare.default]).
  bool defaulted_comparison_body(u32 item) const {
    if (!defaulted_body(item)) return false;
    const auto& it = items_->items[item];
    for (u32 t = it.begin; t + 1 < it.body_begin; ++t)
      if (r_->tokens[t].kind == lex::Tk::kw_operator &&
          (r_->tokens[t + 1].kind == lex::Tk::equalequal || r_->tokens[t + 1].kind == lex::Tk::spaceship))
        return true;
    return false;
  }
  // A defaulted comparison operator function ([class.compare.default]) of a class completed here.
  bool defaulted_comparison(EntityId f) const { return defaulted_comparisons_.contains(f); }
  // [class.eq]: the result of defaulted comparison `f`'s implicit definition, whose parameters are
  // the locals `params` (the class's members compared with the object parameter's first).
  std::optional<Ex> defaulted_comparison_result(sema::Sema& sm, const ast::DeclSema& f, std::span<const u32> params);
  // An accepted in-class defaulted special member has a definition and no token body to analyse.
  bool defaulted_member_definition(u32 item, const ast::DeclSema& d) const {
    const auto& it = items_->items[item];
    if (d.entity == EntityId::none || !(d.flags & sema::decl_flag::member) ||
        it.parent == items::none || items_->items[it.parent].kind != ItemKind::class_def || !defaulted_body(item))
      return false;
    return (d.flags & (sema::decl_flag::constructor | sema::decl_flag::destructor)) ||
           (d.kind == ast::DeclKind::function && w_->ins.names.spelling(w_->entities.rec(d.entity).name) == "operator=");
  }
  // `class_def(C)` (ast.md §3.6) of the class item `item`: the records of its members, each its
  // own item, analysed at the class's prefix (§4.2). It also fills this unit's class table
  // (`classes`), which member lookup and the layout read until #33 has them.
  const Result<ast::ClassDef>& class_def(u32 item);
  // The records of the classes and enumerations this unit has analysed.
  const sema::Classes& classes() const { return classes_; }
  // Class and enumeration layouts, and optionally constructor and destructor signatures,
  // affected by annotations erased from their types.
  std::set<EntityId> uncertain_object_layouts(bool include_lifecycle_signatures = false) const;
  // The defining pattern selected for an instantiated class, including a partial specialization.
  std::optional<u32> class_pattern_item(EntityId c) const {
    auto it = class_patterns_.find(std::to_underlying(c));
    return it == class_patterns_.end() ? std::nullopt : std::optional(it->second);
  }
  // This unit's declaration of member `e` in its class, once the class is analysed here.
  std::optional<DeclId> member_decl(EntityId e) const {
    auto it = member_decls_.find(std::to_underlying(e));
    return it == member_decls_.end() ? std::nullopt : std::optional(it->second);
  }
  // ABI attributes on declarations outside the entity's ordinary declaration records.
  bool has_unapplied_declaration_attributes(EntityId e) const { return unapplied_declaration_attributes_.contains(e); }
  const std::set<EntityId>& unapplied_declaration_attributes() const { return unapplied_declaration_attributes_; }
  bool class_rtti_declaration_has_unapplied_abi(EntityId cls, u32 item, bool friend_declaration) const;
  bool peer_root_vtable_visible(EntityId cls) const;
  // Whether no attribute on the heads of the class's declarations, and no pragma, can change its
  // descriptor's ABI. A namespace's visibility attribute is not applied to descriptors yet (#3766).
  bool class_rtti_default_visible(EntityId cls) const;
  bool plain_class_template_type(EntityId cls) const;
  bool plain_class_template_function(EntityId pattern, u32 definition) const;
  // Empty on unsupported declarations, or EntityId::none when a peer owns the derived table.
  std::optional<EntityId> automatic_derived_vtable_key(EntityId cls) const;
  bool peer_pure_dispatch(EntityId cls) const;
  bool has_typed_dynamic_cast() const { return has_typed_dynamic_cast_; }
  // `described`: the unit's general dynamic-class emission supplies both descriptors.
  enum class TypedCastRtti { unsupported, imported, keyless_base, described };
  TypedCastRtti peer_typed_dynamic_cast(EntityId source, EntityId target) const;
  // A fieldless virtual root whose destructor may be emitted against a peer's table (#136).
  bool peer_root_destructor_producer(EntityId cls) const;
  bool peer_root_destructor_observer(EntityId function, EntityId cls) const;
  struct DerivedVirtualDestructor {
    EntityId base;
    EntityId destructor;
    EntityId base_destructor;
    u64 size;
    bool owns_derived_key = false;
  };
  std::optional<DerivedVirtualDestructor> derived_virtual_destructor_ownership(EntityId cls) const;
  // Whether an ordinary written definition can also supply its ELF base-object entry point (#136).
  bool supports_base_object_variant(EntityId function, const std::set<EntityId>& uncertain_layouts,
                                    std::vector<EntityId>* layout_inputs = nullptr) const;

  // The parsed class-key of a defining item ([class.union]).
  bool class_rec_is_union(u32 item) const {
    auto head = class_heads_.find(item);
    return head != class_heads_.end() && classes_.is_union_class(head->second.entity) == true;
  }
  // An entity's GNU asm label: its symbol as written (docs/EXTENSIONS.md); empty if it has none.
  std::string asm_label(EntityId e) const {
    auto it = asm_labels_.find(std::to_underlying(e));
    return it == asm_labels_.end() ? std::string() : it->second.spelling;
  }
  std::optional<ast::Loc> asm_label_site(EntityId e) const {
    auto it = asm_labels_.find(std::to_underlying(e));
    if (it == asm_labels_.end()) return std::nullopt;
    return ast::Loc{id(it->second.item), it->second.offset};
  }
  struct SymbolAttrs {
    bool used = false;
    std::optional<u32> constructor_priority{};
    std::optional<u32> init_priority{};
    std::string export_name{};
    std::string import_module{};
    std::string import_name{};
    u32 var_align = 0;
  };
  const SymbolAttrs* symbol_attrs(EntityId e) const {
    auto it = symbol_attrs_.find(std::to_underlying(e));
    return it == symbol_attrs_.end() ? nullptr : &it->second;
  }
  EntityId member_pattern_entity(EntityId spec) const {
    auto it = member_patterns_.find(std::to_underlying(spec));
    if (it == member_patterns_.end()) return EntityId::none;
    const MemberOf of = it->second;
    auto cell_it = class_member_cells_.find(std::pair(of.item, std::to_underlying(of.spec)));
    if (cell_it == class_member_cells_.end() || !item_cells_[of.item])
      return EntityId::none;
    const auto inst = w_->ins.seqs.elements(cell_it->second.value.decls);
    const auto pattern = w_->ins.seqs.elements(item_cells_[of.item]->value.decls);
    for (std::size_t i = 0; i < inst.size() && i < pattern.size(); ++i) {
      if (inst[i].entity == spec) return pattern[i].entity;
    }
    return EntityId::none;
  }
  // Whether class `c` is complete at `item` ([class.mem.general]): its definition is an earlier
  // item that does not enclose `item`.
  // A function body inside the class is a complete-class context ([class.mem.general]); past
  // the closing brace of the class an item defines (`own`), that class is complete too.
  bool is_complete(EntityId c, u32 item, bool body = false, bool own = false);
  // The outermost class that encloses item `item`, or none ([class.nest]).
  u32 outer_class(u32 item) const {
    u32 outer = items::none;
    for (u32 p = items_->items[item].parent; p != items::none && items_->items[p].kind == ItemKind::class_def;
         p = items_->items[p].parent)
      outer = p;
    return outer;
  }
  // Whether item `d` is nested in the outermost class that encloses item `item`.
  bool within_outer_class(u32 d, u32 item) const {
    const u32 outer = outer_class(item);
    return outer != items::none && d > outer && d <= last_member(outer);
  }
  // Whether the outermost class that encloses item `item` is being defined: its definition or one
  // of its members' declarations is being analysed.
  bool defining_outer_class(u32 item) const {
    const u32 outer = outer_class(item);
    return outer != items::none && std::ranges::any_of(running_, [&](u32 key) {
             const u32 k = key & ~class_def_key(0);
             return k >= outer && k <= last_member(outer);
           });
  }
  // The last item nested in `k`, or `k` (items are in preorder).
  u32 last_member(u32 k) const {
    while (!items_->items[k].members.empty()) k = items_->items[k].members.back();
    return k;
  }

  // Local classes ([class.local], docs/design/local-classes.md), by item: the entity their block's
  // analysis gave them, and what that block declared before their class-head.
  struct LocalClass {
    EntityId entity = EntityId::none;
    std::shared_ptr<const sema::OuterBlock> block;
  };
  std::map<u32, LocalClass> local_classes_;
  std::set<std::pair<u32, u32>> used_outer_locals_;
  struct LocalEnum {
    std::shared_ptr<const sema::OuterBlock> block;
    u32 ordinal;
  };
  std::map<u32, LocalEnum> local_enums_;
  std::set<u32> local_owners_analysed_;  // the items whose analysis a local type asked for
  std::set<EntityId> local_declared_;     // local classes an elaborated-type-specifier declared
  // A local class's entity: its function's `ordinal`-th local class of its name.
  EntityId local_class_entity(sema::Sema& s, EntityId scope, NameId name, u32 ordinal, bool pattern,
                              bool typedef_name = false) {
    sema::EntityRec r{sema::EntityKind::class_, name, {}, LangLinkage::cxx, s.closure_linkage(scope), {}, scope};
    r.head = ast::mix(ast::seed("ycxx.sema.local-class"), u64(ordinal));
    r.ordinal = ordinal;
    r.local_class = true;
    r.typedef_class_name = typedef_name;
    // In a template's definition the class is a templated entity: a dependent type, which each
    // specialization's own class replaces ([temp.dep.type]/9).
    r.closure_pattern = pattern;
    return w_->entities.entity(std::move(r));
  }
  // How many local classes of `scope` named `name`, other than `self`, are known.
  u32 local_class_ordinal(EntityId scope, NameId name, EntityId self = EntityId::none) const {
    std::set<EntityId> known;  // a class declared, then defined, is one class
    auto count = [&](EntityId e) {
      const sema::EntityRec& r = w_->entities.rec(e);
      if (e != self && r.scope == scope && r.name == name) known.insert(e);
    };
    for (const auto& [k, l] : local_classes_) count(l.entity);
    for (EntityId e : local_declared_) count(e);
    return u32(known.size());
  }
  // An elaborated-type-specifier `class-key identifier` that names no visible class, in a block:
  // it declares a local class in that block ([basic.scope.pdecl]/7, [dcl.type.elab]).
  std::optional<QualType> declare_local_class(sema::Sema& s, NameId name, Tk key, u32 at) {
    const EntityId scope = s.local_scope();
    if (scope == EntityId::none) return std::nullopt;
    const EntityId e = local_class_entity(s, scope, name, local_class_ordinal(scope, name), s.in_pattern());
    local_declared_.insert(e);
    classes_.record_class_key(e, key == Tk::kw_union);
    const QualType type = w_->types.class_type(e);
    s.local_class_tag(name, type, at);
    return type;
  }
  // The local class item that is or encloses item `k`, none if there is none.
  u32 local_class_item(u32 k) const {
    if (k >= items_->items.size()) return items::none;  // a point past the items (`end()`)
    for (; k != items::none; k = items_->items[k].parent)
      if (items_->items[k].local_owner != items::none && items_->items[k].kind == ItemKind::class_def) return k;
    return items::none;
  }
  // Once: an owner whose analysis does not reach a local type (an error before it) defines none.
  void analyze_local_owner(u32 owner) {
    if (!local_owners_analysed_.insert(owner).second) return;
    if (items_->items[owner].kind == ItemKind::declaration) {
      if (std::ranges::find(running_, owner) == running_.end()) item_sema(owner);
    } else if (std::ranges::none_of(running_bodies_, [&](const Running& r) { return r.item == owner; })) {
      analyze_body(owner);
    }
  }
  // Local class item `k`'s record. Its block, the body or declaration part of the item that owns
  // it, is analysed first: its analysis defines the class.
  const LocalClass* local_class(u32 k) {
    if (auto it = local_classes_.find(k); it != local_classes_.end()) return &it->second;
    analyze_local_owner(items_->items[k].local_owner);
    auto it = local_classes_.find(k);
    return it == local_classes_.end() ? nullptr : &it->second;
  }
  // The local classes of templated functions' specializations ([temp.inst]/3), by entity: the
  // class item they are instantiated from, and the specialization's block around it.
  struct LocalInstance {
    u32 item;
    std::shared_ptr<const sema::OuterBlock> block;
  };
  std::map<u32, LocalInstance> local_instances_;
  // The block around the local class that is or encloses item `k`: that of `spec`, a local class
  // specialization whose member `k` is being instantiated, else the definition's.
  std::shared_ptr<const sema::OuterBlock> local_block(u32 k, EntityId spec = EntityId::none) {
    const u32 l = local_class_item(k);
    if (l == items::none) return nullptr;
    if (auto it = local_instances_.find(std::to_underlying(spec)); spec != EntityId::none && it != local_instances_.end())
      return it->second.block;
    const LocalClass* local = local_class(l);
    return local ? local->block : nullptr;
  }
  std::optional<Parser::LocalType> define_local_class(u32 owner, u32 index, sema::Sema& s, u32 at);
  std::optional<Parser::LocalType> define_local_enum(u32 owner, u32 index, sema::Sema& s, u32 at);

  // `visible_decls(::, name, at item)` (§B2): the global-namespace declarations of `name` in the
  // items before `item`, and in `item` itself when `self`.
  // Unqualified lookup ([basic.lookup.unqual]) of `name` at `item` (and in it, when `self`),
  // starting in namespace `from`: the first enclosing namespace that declares it before the
  // point, counting the namespaces using-directives nominate where [namespace.udir]/2 puts them.
  // `block` are the namespaces block-scope using-directives at the point nominate.
  // A friend class-template declaration stops at the starting namespace ([dcl.type.elab]).
  enum class LookupNames { all, types, qualifiers, using_declaration, immediate_call };
  enum class HideTags { none, functions, ordinary };

  void filter_lookup(std::vector<DeclId>& declarations, LookupNames filter) {
    if (filter == LookupNames::all || filter == LookupNames::using_declaration ||
        filter == LookupNames::immediate_call) return;
    std::erase_if(declarations, [&](DeclId id) {
      auto d = decl_sema(id);
      return !d || d->entity == EntityId::none ||
             (!sema::Sema::is_type(d->kind) && !(filter == LookupNames::qualifiers && d->kind == ast::DeclKind::namespace_));
    });
  }

  std::vector<DeclId> visible_decls(std::string_view name, u32 item, bool self, const std::string& from,
                                    std::span<const EntityId> block = {}, LookupNames filter = LookupNames::all,
                                    bool innermost_only = false, EntityId starting_namespace = EntityId::none) {
    const auto* starting_profile = namespace_lookup_profile(starting_namespace);
    auto context_namespace = [&](const std::string& path) {
      if (starting_profile) return namespace_lookup_entity(path, *starting_profile);
      return clang_namespaces_.empty() ? EntityId::none : local_namespace_lookup_entity(path, item);
    };
    // Each nominated namespace, and those its own directives nominate ([namespace.udir]/4), with
    // the namespace that encloses both it and the directive: where its names appear.
    std::vector<std::pair<EntityId, std::string>> nominated;  // (namespace, level)
    auto add = [&](const std::string& at, EntityId target) {
      for (EntityId t : closure(target, item)) nominated.push_back({t, common_ancestor(at, namespace_path(t))});
    };
    for (const Directive& d : directives_) {
      if (!d.target && !d.alias && d.item < item) item_sema(d.item);  // resolves it
      if (d.alias || d.item >= item || !d.target || !encloses(d.at, from)) continue;
      if (!clang_namespaces_.empty() &&
          local_namespace_lookup_entity(d.at, d.item) != context_namespace(d.at)) continue;
      add(d.at, *d.target);
    }
    for (EntityId t : block) add(from, t);
    auto declarations = [&](const std::string& path, EntityId selected) {
      const auto hiding = filter == LookupNames::immediate_call ? HideTags::functions : HideTags::none;
      return declared_in(name, path, item, self, /*inhabit=*/false, /*bound_functions=*/false,
                         hiding, std::nullopt, selected);
    };
    for (std::string level = from;; level = parent_of(level)) {
      std::vector<DeclId> r = declarations(level, context_namespace(level));
      for (const auto& [t, at] : nominated)
        if (at == level) {
          std::vector<DeclId> more = declarations(namespace_path(t), t);
          r.insert(r.end(), more.begin(), more.end());
        }
      filter_lookup(r, filter);
      if (!r.empty() || level.empty() || innermost_only) return r;
    }
  }
  std::vector<DeclId> visible_decls(std::string_view name, u32 item, bool self) {
    return visible_decls(name, item, self, ns_of_[item]);
  }
  // `ns` and the namespaces its using-directives nominate before `item`, transitively.
  std::vector<EntityId> closure(EntityId ns, u32 item) {
    std::vector<EntityId> out{ns};
    for (std::size_t i = 0; i < out.size(); ++i) {
      const std::string path = namespace_path(out[i]);
      for (const Directive& d : directives_) {
        if (d.alias || d.item >= item || d.at != path) continue;
        if (namespace_lookup_profile(out[i]) && local_namespace_lookup_entity(path, d.item) != out[i]) continue;
        if (!d.target) item_sema(d.item);
        if (d.target && !std::ranges::contains(out, *d.target)) out.push_back(*d.target);
      }
    }
    return out;
  }
  // A by-name question of the unit's items (#947): the items that declare `name` and pass
  // `kind`'s filter for `path`, which reads only the index. A group's trace keeps the questions
  // its analysis asked; it reads the items that pass through the items view.
  enum class Probe : std::uint8_t { declared_in, declared_in_inhabit, namespace_members, class_members, same_namespace, declares };
  struct NameProbe {
    Probe kind;
    std::string name;
    std::string path;  // "*": any namespace (`declares` a C function)
    auto operator<=>(const NameProbe&) const = default;
  };
  static const std::string& name_ns(const Index& x, u32 item, u32 name) {
    const auto* scopes = x.name_scoped[item];
    return scopes && name < scopes->size() ? (*scopes)[name].first : x.ns_of[item];
  }
  static const std::string& name_eff_ns(const Index& x, u32 item, u32 name) {
    const auto* scopes = x.name_scoped[item];
    return scopes && name < scopes->size() ? (*scopes)[name].second : x.eff_ns[item];
  }
  // Whether lookup in namespace `path` finds a member of `ns`, whose lookup scope is `eff`: `path`
  // is `ns` or encloses it through inline and unnamed namespaces only.
  static bool looks_into(const std::string& eff, const std::string& path, const std::string& ns) {
    return path == ns || (encloses(eff, path) && encloses(path, ns));
  }
  static bool passes(const Index& x, Probe kind, const std::string& path, u32 j, u32 k) {
    switch (kind) {
      case Probe::declared_in: return looks_into(name_eff_ns(x, j, k), path, name_ns(x, j, k));
      case Probe::declared_in_inhabit: return name_ns(x, j, k) == path;
      case Probe::namespace_members: return !x.in_class[j] && x.ns_of[j] == path;
      case Probe::class_members: return x.in_class[j] && x.ns_of[j] == path;
      case Probe::same_namespace: return x.ns_of[j] == path;
      case Probe::declares:
        return path == "*" || looks_into(name_eff_ns(x, j, k), path, name_ns(x, j, k)) ||
               (x.qualified[j] && encloses(name_ns(x, j, k), path));
    }
    return true;
  }
  // The answer to a question: the items that pass, as (item, index in its names), in item order.
  // From the index's scoped lists, the entries `passes` keeps, without visiting the others.
  static std::vector<std::pair<u32, u32>> answer(const Index& x, const NameProbe& q) {
    std::vector<std::pair<u32, u32>> out;
    auto add = [&](const Index::Scoped& scoped) {
      if (auto f = scoped.find({q.name, q.path}); f != scoped.end()) out.insert(out.end(), f->second.begin(), f->second.end());
    };
    auto add_qualified = [&] {
      if (auto f = x.qualified_by_name.find(q.name); f != x.qualified_by_name.end()) out.insert(out.end(), f->second.begin(), f->second.end());
    };
    if (q.kind == Probe::declares && q.path == "*") {
      if (auto f = x.by_name.find(q.name); f != x.by_name.end()) out = f->second;
      return out;
    }
    switch (q.kind) {
      case Probe::declared_in: add(x.by_scope); add(x.by_lookup_scope); break;
      case Probe::declared_in_inhabit: add(x.by_scope); break;
      case Probe::namespace_members: case Probe::class_members: case Probe::same_namespace: add(x.by_item_scope); break;
      case Probe::declares: add(x.by_scope); add(x.by_lookup_scope); add_qualified(); break;
    }
    // In item order, once each, as `passes` keeps them.
    std::ranges::sort(out);
    out.erase(std::ranges::unique(out).begin(), out.end());
    std::erase_if(out, [&](std::pair<u32, u32> e) { return !passes(x, q.kind, q.path, e.first, e.second); });
    return out;
  }
  // Records the questions this Program asks into `probes` (#947).
  void record_probes(std::set<NameProbe>* probes) { probes_ = probes; }
  // Records a question before the caller walks `named(name)`, skipping each entry that fails
  // `passes` before it reads the item. Recorded whether or not any item declares the name: an
  // item that declares it later changes the answer.
  void ask(Probe kind, std::string_view name, const std::string& path) {
    if (probes_ && !(last_probe_.kind == kind && last_probe_.name == name && last_probe_.path == path)) {
      last_probe_ = {kind, std::string(name), path};
      probes_->insert(last_probe_);
    }
  }
  // Qualified lookup in namespace `ns` ([namespace.qual]/2): its own declarations, or, when it has
  // none, those of the namespaces its using-directives nominate.
  std::vector<DeclId> qualified_decls(std::string_view name, const std::string& ns, u32 item, bool self,
                                     LookupNames filter = LookupNames::all, bool direct_only = false,
                                     bool expression_lookup = false, EntityId namespace_view = EntityId::none);
  // What the using-declarations that inhabit namespace `path` before `item` introduce under
  // `name`; an inline or unnamed member namespace's are not among them ([basic.scope.scope]/4).
  std::vector<DeclId> used_in(std::string_view name, const std::string& path, u32 item) {
    std::vector<DeclId> r;
    ask(Probe::namespace_members, name, path);
    for (auto [j, k] : named(name)) {
      if (j >= item) break;
      if (!Program::passes(*ix_, Probe::namespace_members, path, j, k)) continue;
      const items::DeclName& n = items_->items[j].names[k];
      if ((n.flags & items::name_flag::unknown) && std::ranges::find(running_, j) == running_.end()) {
        item_sema(j);
        if (auto t = using_targets_.find({j, n.ordinal}); t != using_targets_.end())
          r.insert(r.end(), t->second.begin(), t->second.end());
      }
    }
    return r;
  }
  // The names items declare under `name`, as (item, index in its names), in order.
  std::span<const std::pair<u32, u32>> named(std::string_view name) const {
    auto f = by_name_.find(name);
    return f == by_name_.end() ? std::span<const std::pair<u32, u32>>{} : std::span{f->second};
  }
  // [basic.scope.scope], [basic.link]: friend declarations can correspond in their target
  // namespace without binding the name there. Read earlier source items even if nothing else
  // has asked for the containing class yet.
  std::vector<DeclId> hidden_friends_before(std::string_view name, u32 item,
                                           std::optional<u32> enclosing_class = std::nullopt) {
    std::vector<DeclId> result;
    ask(Probe::same_namespace, name, ns_of_[item]);
    for (auto [j, k] : named(name)) {
      if (j >= item) break;
      if (!Program::passes(*ix_, Probe::same_namespace, ns_of_[item], j, k)) continue;
      const items::Item& candidate = items_->items[j];
      if (enclosing_class && candidate.parent != *enclosing_class) continue;
      const items::DeclName& n = candidate.names[k];
      if (!(n.flags & items::name_flag::friend_) || ns_of_[j] != ns_of_[item] || !namespace_class_friend(j)) continue;
      DeclId d{id(j), ast::make_decl_ord(ast::DeclClass::syntactic, n.ordinal)};
      if (decl_sema(d) && ordinary_friend_items_.contains(j)) result.push_back(d);
    }
    return result;
  }
  // A friend in a non-template class of a namespace, or in a named class nested in such classes
  // ([class.friend]/6-7): its target scope is the innermost enclosing namespace. An unnamed
  // nested class is analysed as part of its enclosing member declaration, so it is not one. An
  // explicit specialization of a class template is such a class, also as an enclosing one (#2109).
  bool namespace_class_friend(u32 item) const {
    u32 parent = items_->items[item].parent;
    if (parent == items::none || items_->items[parent].kind != ItemKind::class_def) return false;
    for (u32 p = parent;; p = items_->items[p].parent) {
      if (items_->items[p].template_depth != 0) return false;
      if (in_global_scope(p)) return true;
      if (!named_nested_class(p)) return false;
      const u32 outer = items_->items[p].parent;
      if (outer == items::none || items_->items[outer].kind != ItemKind::class_def) return false;
    }
  }
  // A friend in a class template, or a partial specialization, of a namespace ([temp.friend]).
  bool namespace_class_template_friend(u32 item) const {
    u32 parent = items_->items[item].parent;
    return parent != items::none && items_->items[parent].kind == ItemKind::class_def &&
           in_global_scope(parent) && items_->items[parent].template_depth == 1;
  }
  // A friend in a named member class or member class template, at any depth, of a class or class
  // template of a namespace, with a template among them, or in a member class template defined
  // outside its class template: each specialization's member class declares its own
  // ([class.friend]/6-7, [temp.inst]/3, #2109, #340). Not in an explicit specialization of a
  // member class.
  bool member_class_template_friend(u32 item) const {
    u32 p = items_->items[item].parent;
    if (p == items::none || items_->items[p].kind != ItemKind::class_def) return false;
    bool templated = false;
    for (;; p = items_->items[p].parent) {
      if (items_->items[p].specialization) return false;
      // A member class template of a class template defined outside it, after both heads.
      if (in_global_scope(p) && items_->items[p].template_depth == 2) return true;
      if (member_class_template(p))
        templated = true;
      else if (!named_nested_class(p) || items_->items[p].template_depth != 0)
        return false;
      const u32 outer = items_->items[p].parent;
      if (outer == items::none || items_->items[outer].kind != ItemKind::class_def) return false;
      if (in_global_scope(outer))
        return items_->items[outer].template_depth == 1 || items_->items[outer].template_depth == 2 ||
               (templated && items_->items[outer].template_depth == 0 && !items_->items[outer].specialization);
    }
  }
  // The declarations of `name` that are members of namespace `path` ([namespace.memdef]) before
  // the point: of its own definitions, and, unless `inhabit`, of its inline and unnamed members.
  // A using-declaration's name stands for what it introduces (query-engine.md, "Using-declarations").
  // The ADL search uses `bound_functions` to check where direct declarations bind their names.
  std::vector<DeclId> declared_in(std::string_view name, const std::string& path, u32 item, bool self,
                                  bool inhabit = false, bool bound_functions = false,
                                  HideTags hide_tags = HideTags::none,
                                  std::optional<std::string_view> inline_from = std::nullopt,
                                  EntityId namespace_view = EntityId::none);
  // [basic.lookup.argdep]/4: search the innermost non-inline namespace and its inline namespace
  // set. In each namespace search only its own declarations, including using-declarator targets
  // fixed at their locus ([basic.lookup.general], [namespace.udecl]).
  std::vector<ast::DeclSema> adl_functions(EntityId ns, ast::NameId name, u32 item, bool self) {
    const u32 limit = item + (self ? 1 : 0);
    std::string path = namespace_path(ns);
    while (is_inline_namespace(path, limit)) path = parent_of(path);
    std::vector<std::string> scopes{std::move(path)};
    std::vector<DeclId> decls;
    std::string_view spelling = w_->ins.names.spelling(name);
    for (std::size_t i = 0; i < scopes.size(); ++i) {
      auto own = declared_in(spelling, scopes[i], item, self, /*inhabit=*/true, /*bound_functions=*/true);
      decls.insert(decls.end(), own.begin(), own.end());
      append_inline_children(scopes, scopes[i], limit);
    }
    // A using-declarator contributes the original declarations. Prefer the latest redeclaration
    // actually found for each function, which also has the defaults known at that declaration.
    std::ranges::sort(decls, {}, [&](DeclId d) { return std::pair{index(d.item), ast::number_of(d.ord)}; });
    std::vector<ast::DeclSema> result;
    for (DeclId d : decls | std::views::reverse)
      if (auto s = decl_sema(d); s && s->entity != EntityId::none && s->kind == ast::DeclKind::function &&
          !std::ranges::contains(result, s->entity, &ast::DeclSema::entity))
        result.push_back(*s);
    return result;
  }
  static std::string parent_of(const std::string& p) {
    auto cut = p.rfind("::");
    return cut == std::string::npos ? "" : p.substr(0, cut);
  }
  const std::map<std::string, std::vector<InlineNamespace>>& inline_namespaces() const {
    return imported_inline_namespaces_ ? *imported_inline_namespaces_ : ix_->inline_namespaces;
  }
  void append_inline_children(std::vector<std::string>& scopes, const std::string& path, u32 limit) const {
    const auto& namespaces = inline_namespaces();
    if (auto children = namespaces.find(path); children != namespaces.end())
      for (const InlineNamespace& child : children->second)
        if (child.item < limit) scopes.push_back(child.path);
  }
  bool is_inline_namespace(const std::string& path, u32 limit) const {
    if (path.empty()) return false;
    auto inlines = inline_namespaces().find(parent_of(path));
    if (inlines == inline_namespaces().end()) return false;
    auto child = std::ranges::find(inlines->second, path, &InlineNamespace::path);
    return child != inlines->second.end() && child->item < limit;
  }
  bool local_namespace_inline(const std::string& path, u32 item) const {
    const auto variants = clang_namespaces_.find(path);
    if (variants == clang_namespaces_.end()) return is_inline_namespace(path, item + 1);
    for (u32 enclosing = item; enclosing != items::none; enclosing = items_->items[enclosing].parent)
      if (auto local = clang_local_namespaces_.find({enclosing, path}); local != clang_local_namespaces_.end())
        return local->second;
    return variants->second.inlined <= item && variants->second.ordinary > item;
  }
  bool namespace_view_matches(EntityId view, auto&& namespace_is_inline) const {
    const auto* requested = namespace_lookup_profile(view);
    if (!requested) return true;
    for (std::string scope = namespace_path(view); !scope.empty(); scope = parent_of(scope)) {
      const auto known = clang_namespaces_.find(scope);
      if (known == clang_namespaces_.end() ||
          known->second.ordinary == items::none || known->second.inlined == items::none)
        continue;
      if (std::ranges::contains(*requested, scope) != namespace_is_inline(scope)) return false;
    }
    return true;
  }
  // Whether `item` is the first to define namespace `path` as inline although an earlier definition
  // did not ([namespace.def.general]/3: only an original namespace definition can make it inline).
  bool reopened_as_inline(const std::string& path, u32 item) const {
    if (auto variants = clang_namespaces_.find(path); variants != clang_namespaces_.end())
      return ix_->written_inline.contains({item, path}) &&
             variants->second.ordinary < item && variants->second.inlined >= item;
    auto first = ix_->first_definitions.find(path);
    auto imported = imported_namespace_definitions_.find(path);
    const bool defined_before = (first != ix_->first_definitions.end() && first->second < item) ||
        (imported != imported_namespace_definitions_.end() && imported->second < item);
    auto inlines = ix_->inline_namespaces.find(parent_of(path));
    if (!defined_before || inlines == ix_->inline_namespaces.end() || is_inline_namespace(path, item))
      return false;
    auto child = std::ranges::find(inlines->second, path, &InlineNamespace::path);
    return child != inlines->second.end() && child->item == item;
  }
  static bool encloses(std::string_view outer, std::string_view inner) {
    return outer.empty() || inner == outer ||
           (inner.size() > outer.size() + 2 && inner.starts_with(outer) && inner.substr(outer.size(), 2) == "::");
  }
  static std::string common_ancestor(std::string a, const std::string& b) {
    while (!encloses(a, b)) a = parent_of(a);
    return a;
  }

  // What item_sema learns of each entity, for constant evaluation (§B7): its declarations, the
  // constant a variable usable in constant expressions was initialized with ([expr.const]), and a
  // function's defining item, each with the item that said it. An answer at `item` sees only what
  // items up to it said, so it does not depend on which other cells have run (§A1).
  void declared(const ast::DeclSema& d, u32 item, bool replayed_class = false);
  const sema::EnumRec* defining_enum(EntityId e) const {
    for (const auto* active = defining_enum_; active; active = active->previous)
      if (active->entity == e) return &active->record;
    return nullptr;
  }
  // Template operations at the end of the unit, whose templates' declarations it knows.
  sema::Templates templates() {
    sema::Templates t(*w_, classes_);
    t.compatibility = compatibility();
    t.defining_enum_is_scoped = [this](EntityId e) -> std::optional<bool> {
      if (const auto* record = defining_enum(e)) return record->scoped;
      return std::nullopt;
    };
    t.template_decl = [this](EntityId e) { return declaration(e, end()); };
    t.variable_constant = [this](EntityId spec) { return constant_value(spec, end()); };
    t.variable_global = [this](EntityId spec) { return global(spec, end()); };
    return t;
  }
  void set_constant(EntityId e, ConstId c, u32 item) { constants_[std::to_underlying(e)] = {item, c}; }
  bool has_constant(EntityId e) const { return constants_.contains(std::to_underlying(e)); }
  // The current instantiation of the class template item `item` defines ([temp.dep.type]): the
  // class its members belong to while the template is analysed.
  void current_instantiation(EntityId spec, u32 item, const ast::DeclSema& head) {
    class_items_.emplace(std::to_underlying(spec), item);
    class_entities_.emplace(item, spec);
    class_heads_.emplace(item, head);
  }
  // A function's explicit instantiation ([temp.explicit]) at `item`: a declaration
  // (`extern template`) or a definition. The first of each kind counts.
  void explicitly_instantiated(EntityId e, u32 item, bool definition) {
    (definition ? instantiation_definitions_ : instantiation_declarations_).emplace(std::to_underlying(e), item);
  }
  // Whether function `e` is the subject of an explicit instantiation declaration before `item`
  // and of no explicit instantiation definition there ([temp.explicit]/12: a definition follows
  // the declaration). Unless it is inline or its return type is deduced, it is then a declared
  // specialization, not instantiated in this unit ([temp.inst]/1).
  bool instantiation_declared(EntityId e, u32 item) {
    specializations_before(e, item);
    const u32 key = std::to_underlying(e);
    auto declaration = instantiation_declarations_.find(key);
    if (declaration == instantiation_declarations_.end() || declaration->second >= item) return false;
    auto definition = instantiation_definitions_.find(key);
    return definition == instantiation_definitions_.end() || definition->second > item;
  }
  // Whether `e` is explicitly specialized before `item` ([temp.expl.spec]): then it is never
  // instantiated from its template.
  bool explicitly_specialized(EntityId e, u32 item) {
    specializations_before(e, item);
    auto it = explicit_specs_.find(std::to_underlying(e));
    return it != explicit_specs_.end() && it->second < item;
  }
  // Analyses the explicit and partial specializations before `item`, so what is said of a
  // specialization there does not depend on which cells ran first (§A1).
  // They are the index's list, so a group's Program reads only them (#947).
  void specializations_before(u32 item) {
    const std::vector<u32>& specs = ix_->specializations;
    for (; spec_scan_ < specs.size() && specs[spec_scan_] < item; ++spec_scan_)
      if (!std::ranges::contains(running_, specs[spec_scan_])) item_sema(specs[spec_scan_]);
  }
  // Those of them that can specialize `e`, or a template `e` specializes: the items that declare
  // its name, and those that declare no plain identifier. Every other answer about `e` is the same
  // (§A1). A group's Program then reads only the header specializations it asks about, not all of
  // them for its first question (#1704).
  void specializations_before(EntityId e, u32 item) {
    const std::vector<u32>& specs = ix_->specializations;
    if (spec_scan_ == specs.size() || specs[spec_scan_] >= item) return;  // all of them are read
    const std::string_view name = w_->ins.names.spelling(w_->entities.rec(e).name);
    if (!plain_identifier(name)) return specializations_before(item);
    auto scan = [&](const std::vector<u32>& candidates, std::size_t& scanned) {
      for (; scanned < candidates.size() && candidates[scanned] < item; ++scanned)
        if (!std::ranges::contains(running_, candidates[scanned])) item_sema(candidates[scanned]);
    };
    scan(ix_->unnamed_specializations, unnamed_spec_scan_);
    if (auto named = ix_->specializations_by_name.find(name); named != ix_->specializations_by_name.end())
      scan(named->second, named_spec_scan_[name]);
  }
  // The specializations from item `first` on, for the END checks of a group that begins there
  // (`analyze_group`): one before it is the earlier groups' to check against their own uses.
  void specializations_from(u32 first) {
    const std::vector<u32>& specs = ix_->specializations;
    for (auto k = std::ranges::lower_bound(specs, first); k != specs.end(); ++k)
      if (!std::ranges::contains(running_, *k)) item_sema(*k);
  }
  // A partial specialization of a template: its item, and the specialization of its parameters it
  // is the pattern of, whose arguments are the partial specialization's.
  struct Partial {
    u32 item;  // its definition's, or its first declaration's while it has none
    EntityId entity;
    bool defined;
  };
  struct PartialReplay {
    u32 begin;
    ast::DeclSema primary;
    std::vector<u32> dependent_calls;
  };
  // Whether class `c` is the pattern of a partial specialization defined before `item`, whose
  // members may be defined outside it ([temp.spec.partial.member]).
  bool partial_pattern(EntityId c, u32 item) {
    specializations_before(c, item);
    auto it = partials_.find(std::to_underlying(w_->entities.rec(c).templ));
    return it != partials_.end() &&
           std::ranges::any_of(it->second, [&](const Partial& p) { return p.entity == c && p.defined && p.item < item; });
  }
  // What a specialization is instantiated from ([temp.spec.partial.match]): the most specialized of
  // its template's partial specializations declared before `point` that match it, and the
  // arguments of that one's parameters; none for the primary template. `ambiguous` when no match
  // is more specialized than the others.
  struct Chosen {
    u32 item = 0;
    sema::Bindings args;
    bool ambiguous = false;
    bool defined = true;  // a partial specialization only declared leaves the specialization incomplete
  };
  std::optional<std::vector<ast::TemplateArg>> substitute_partial_args(
      u32 item, u32 point, std::span<const ast::TemplateParamSema> params, std::span<const ast::TemplateArg> pattern,
      sema::Bindings args);
  std::optional<Chosen> choose_partial(EntityId spec, u32 point);
  // An ambiguous choice of partial specialization, said once for each specialization.
  // ------------------------------------------------------------ constraints ([temp.constr])

  // Whether normal form `c` is satisfied at `point` ([temp.constr.sat]): a conjunction when both
  // are, a disjunction when either is, an atom by `atom_satisfied`; none while an atom's mapping
  // still names a template parameter.
  std::optional<bool> satisfied(ConstId c, u32 point);
  std::optional<bool> fold_satisfied(ConstId c, const ast::VFoldConstraint& fold, u32 point) {
    const auto key = std::to_underlying(c);
    if (auto saved = atoms_.find(key); saved != atoms_.end()) return saved->second;
    const auto packs = w_->ins.seqs.elements(fold.bound);
    if (packs.empty()) return std::nullopt;
    const auto size = w_->ins.seqs.size(packs.front().elements);
    if (std::ranges::any_of(packs, [&](const auto& pack) { return w_->ins.seqs.size(pack.elements) != size; }))
      return atoms_[key] = false;
    auto t = templates();
    for (u32 element = 0; element < size; ++element) {
      // At the point, as an atom's mapping outside a fold is: `typename decay<Args>::type` names
      // a member of the element's class (#2657).
      auto operand = substitute_constraint_at(fold.operand, t.fold_element_bindings(packs, element), point);
      auto value = operand ? satisfied(*operand, point) : std::optional(false);
      if (!value) return std::nullopt;
      if (operand && satisfaction_failed(*operand)) {
        atom_errors_.insert(key);
        return atoms_[key] = false;
      }
      if (*value == (fold.op == 1)) return atoms_[key] = *value;
    }
    return atoms_[key] = fold.op == 0;
  }

  // An atomic constraint's satisfaction ([temp.constr.atomic]/3), memoized (`atoms_`): the first
  // evaluation is the program's (/3: a different result elsewhere is ill-formed, no diagnostic
  // required).
  std::optional<bool> atom_satisfied(ConstId c, u32 point);
  std::span<const engine::DiagnosticNote> constraint_failure(ConstId c);
  std::optional<engine::Loc> diagnostic_declaration(EntityId entity, std::optional<QualType> type = std::nullopt,
                                                     u32 before = items::none);
  std::map<u32, std::optional<bool>> atoms_;
  std::map<ConstId, std::vector<engine::DiagnosticNote>> constraint_failures_;
  // The normal forms of concept-ids by (concept, interned arguments) (`Sema::concept_constraint`).
  std::map<std::pair<u32, u32>, ConstId> concept_normal_forms_;
  // A value-dependent explicit-specifier's condition, atom `c` with its mapping substituted
  // ([dcl.fct.spec]): whether the specialization is explicit, none when substitution into it
  // fails ([temp.deduct.general]). Memoized as satisfaction is.
  std::optional<bool> explicit_value(ConstId c, u32 point);
  std::map<u32, std::optional<bool>> explicit_atoms_;
  std::set<u32> atom_errors_;  // the atoms whose satisfaction check raised a hard error
  // Whether an atom of normal form `c` is among them.
  bool satisfaction_failed(ConstId c) {
    if (c == ConstId::none) return false;
    if (w_->ins.values.is<ast::VBoundConstraint>(c)) {
      const auto resolved = bound_satisfaction_.find(c);
      return resolved != bound_satisfaction_.end() && resolved->second && satisfaction_failed(*resolved->second);
    }
    if (w_->ins.values.is<ast::VFoldConstraint>(c)) {
      const auto expression = w_->ins.values.get<ast::VFoldConstraint>(c).expression;
      if (expression != ConstId::none && !w_->ins.values.is<ast::VAtom>(expression)) return satisfaction_failed(expression);
    }
    if (w_->ins.values.is<ast::VConstraint>(c))
      return std::ranges::any_of(w_->ins.seqs.elements(w_->ins.values.get<ast::VConstraint>(c).operands),
                                 [&](ConstId o) { return satisfaction_failed(o); });
    return atom_errors_.contains(std::to_underlying(c));
  }

  // The type of variable template specialization `v` at `point` when it is not its template's:
  // its explicit specialization's, or that of the partial specialization it is instantiated
  // from, with that one's arguments.
  std::optional<QualType> specialization_type(EntityId v, u32 point);
  // At the end of the unit, it is said where the demand being instantiated came from.
  void ambiguous_partial(EntityId spec, u32 point) {
    if (!ambiguous_.emplace(std::to_underlying(spec), point).second) return;
    engine::Loc at = point < end() ? engine::Loc{std::to_underlying(id(point)), 0} : end_at_;
    ast::NameId name = w_->entities.rec(spec).name;
    end_diags_.push_back({at, sema::diag_id(sema::Diag::ambiguous_partial),
                          {{std::to_underlying(name), w_->ins.names.fp(name)}}});
  }

  // The template-heads of the class templates enclosing `item`, outermost first.
  // The leading heads of a member template of a class template defined outside it, before its
  // own ([temp.mem]/1): its body is in their scope too.
  void set_outer_heads(u32 item, std::vector<std::vector<ast::TemplateParamSema>> heads) { outer_heads_[item] = std::move(heads); }
  std::vector<std::vector<ast::TemplateParamSema>> enclosing_heads(u32 item) {
    if (auto o = outer_heads_.find(item); o != outer_heads_.end()) {
      item_sema(item);
      return o->second;
    }
    // A local class and its members are in the scope of the template-heads around its block
    // ([class.local], [temp.pre]/8: templated entities); local classes have no heads of their own.
    if (local_class_item(item) != items::none) {
      const auto block = local_block(item);
      return block ? block->template_scopes : std::vector<std::vector<ast::TemplateParamSema>>{};
    }
    std::vector<std::vector<ast::TemplateParamSema>> r;
    u32 parent = items_->items[item].parent;
    if (parent != items::none && items_->items[parent].kind == ItemKind::class_def && items_->items[parent].template_depth > 0) {
      const ast::ItemSema& ps = item_sema(parent).value;
      if (const auto member_class = member_class_heads_.find(parent); member_class != member_class_heads_.end())
        return {member_class->second};
      // A member class template's members are in the scope of its class's heads too ([temp.mem]/1).
      // Defined outside its class template, they are in the scope of that class's head too.
      if (member_class_template(parent) || outer_heads_.contains(parent)) r = enclosing_heads(parent);
      if (w_->ins.seqs.size(ps.decls) > 0) {
        ast::DeclSema h = w_->ins.seqs.at(ps.decls, 0);
        if (h.flags & sema::decl_flag::template_) r.push_back(w_->ins.seqs.elements(h.template_params));
      }
    } else if (parent != items::none && items_->items[parent].kind == ItemKind::class_def) {
      return enclosing_heads(parent);
    }
    return r;
  }

  // The path of the namespace that is `scope` or encloses it, from the entities' records: a
  // namespace this Program has not met yet has no entry in `ns_paths_`.
  std::string enclosing_namespace_path(EntityId scope) const {
    while (scope != EntityId::none && w_->entities.rec(scope).kind != sema::EntityKind::namespace_)
      scope = w_->entities.rec(scope).scope;
    std::string path;
    for (; scope != EntityId::none; scope = w_->entities.rec(scope).scope) {
      std::string name(w_->ins.names.spelling(w_->entities.rec(scope).name));
      path = path.empty() ? name : name + "::" + path;
    }
    return path;
  }
  // Whether item `j` is a member of a class, or a class enclosing it, whose own item is being
  // analysed: analysing `j` would ask for that item again (its class entity or template heads).
  // Its analysis reads the member when it needs it.
  bool in_running_class(u32 j) const {
    for (u32 p = items_->items[j].parent; p != items::none && items_->items[p].kind == ItemKind::class_def;
         p = items_->items[p].parent)
      if (std::ranges::contains(running_, p)) return true;
    return false;
  }
  // Whether an earlier member of a class that contains item `j` is being analysed: `j`, a friend
  // declaration or a nested class's member, is read once that member is, with its class.
  bool after_running_member(u32 j) const {
    for (u32 p = items_->items[j].parent; p != items::none && items_->items[p].kind == ItemKind::class_def;
         p = items_->items[p].parent)
      if (std::ranges::any_of(running_, [&](u32 r) { return r < j && r > p && items_->items[r].parent == p && last_member(r) < j; }))
        return true;
    return false;
  }
  // Analyses the items up to `point` that may declare `e`, those that declare its name, so that
  // what `declared` recorded of it there does not depend on which items other cells analysed
  // first (§A1, #947). With every earlier item analysed (`analyze_all`) it analyses nothing.
  void ensure_declared(EntityId e, u32 point) {
    if (e == EntityId::none) return;
    u32& scanned = declared_scan_[std::to_underlying(e)];  // items before it are done
    if (scanned > point) return;
    const sema::EntityRec& r = w_->entities.rec(e);
    const std::string_view name = w_->ins.names.spelling(r.name);
    // The namespace it or its class belongs to: an item there declares it, or a qualified one in a
    // namespace enclosing it; a C function may be declared in any ([dcl.link]).
    const std::string path = r.lang == LangLinkage::c ? "*" : enclosing_namespace_path(r.scope);
    ask(Probe::declares, name, path);
    // A member of a class is declared in its class's definition, or by a qualified declaration at
    // namespace scope, never by a member of another class ([class.mem.general]). Reading another
    // class's members would analyse that class out of order (#1835).
    const auto owner = class_items_.find(std::to_underlying(r.scope));
    const auto other_class = [&](u32 j) {
      return owner != class_items_.end() && outer_class(j) != items::none &&
             !(j > owner->second && j <= last_member(owner->second));
    };
    for (auto [j, k] : named(name)) {
      if (j > point) break;
      if (j < scanned || std::ranges::contains(running_, j) || other_class(j)) continue;
      // An item is read only where it can declare `e`, so a group depends on no other (#947).
      if (Program::passes(*ix_, Probe::declares, path, j, k) && !after_running_member(j) && !in_running_class(j)) {
        // An unnamed class nested in a class is analysed with its enclosing member declaration
        // (`unnamed_nested_class_member`), which reads its members: that comes first.
        u32 unnamed = items::none;
        for (u32 p = items_->items[j].parent; p != items::none && nested_class_def(p) &&
                                              items_->items[p].unnamed_type_ordinal != items::none;
             p = items_->items[p].parent)
          unnamed = p;
        if (unnamed != items::none) item_sema(unnamed);
        settle(j);
      }
    }
    scanned = std::max(scanned, point + 1);
  }
  // Native ABI checks run after semantic analysis. Materialize late declarations
  // of the class and slots through the same recorded name queries as ordinary lookup.
  void ensure_virtual_abi_declarations(EntityId cls) {
    ensure_declared(cls, end());
    const auto* record = classes_.find(cls);
    if (!record) return;
    for (const auto& member : record->members)
      if (member.is_virtual) ensure_declared(member.entity, end());
    for (const auto& base : record->bases) ensure_virtual_abi_declarations(base.cls);
  }
  // Whether the template pattern of class `cls` has a dependent or pack-expanded base, which names
  // its class only in a specialization ([temp.dep.type]).
  bool has_dependent_base_pattern(EntityId cls) const {
    const auto item = class_items_.find(std::to_underlying(cls));
    if (item == class_items_.end()) return false;
    const auto base = class_base_patterns_.find(item->second);
    return base != class_base_patterns_.end() && std::ranges::any_of(base->second, [&](const ClassBasePattern& b) {
      return b.base.is_pack_expansion != 0 || w_->types.is_dependent(b.base.type);
    });
  }
  // The base-specifiers of class template pattern `cls`'s definition, as written
  // (`sema::Questions::class_base_pattern`).
  std::optional<std::vector<ast::BaseSpec>> class_base_pattern(EntityId cls) const {
    const auto item = class_items_.find(std::to_underlying(cls));
    if (item == class_items_.end()) return std::nullopt;
    const auto base = class_base_patterns_.find(item->second);
    if (base == class_base_patterns_.end()) return std::nullopt;
    std::vector<ast::BaseSpec> r;
    for (const ClassBasePattern& b : base->second) r.push_back(b.base);
    return r;
  }
  std::optional<ItemId> class_definition_item(EntityId cls) const {
    const auto found = class_items_.find(std::to_underlying(cls));
    return found == class_items_.end() ? std::nullopt : std::optional(id(found->second));
  }
  std::optional<ast::DeclSema> declaration(EntityId e, u32 item) {
    ensure_declared(e, item);
    auto it = decls_.find(std::to_underlying(e));
    std::optional<ast::DeclSema> r;
    if (it != decls_.end())
      for (const auto& [k, d] : it->second)
        if (declared_at(k) <= item) r = completed_declaration(d);
    if (!r)
      for (const auto& source : source_imports_) {
        if (source.item >= item) break;
        for (const auto& entry : source.exports)
          if (entry.declaration.entity == e) return entry.declaration;
      }
    return r;
  }
  bool static_reference_target(EntityId e, u32 item) {
    const auto& entity = w_->entities.rec(e);
    if (entity.kind != sema::EntityKind::variable ||
        (entity.scope != EntityId::none && w_->entities.rec(entity.scope).kind != sema::EntityKind::namespace_))
      return false;
    const auto d = declaration(e, item);
    return d && d->storage != ast::Storage::thread_local_ && d->storage != ast::Storage::automatic;
  }
  // Where item `k`'s declarations are reached in item order: a local class's items are inside the
  // item whose block defines the class, which names them only after the definition ([class.local]).
  u32 declared_at(u32 k) const {
    for (u32 l = local_class_item(k); l != items::none; l = local_class_item(k)) k = items_->items[l].local_owner;
    return k;
  }
  std::optional<ast::DeclSema> replay_function_decl(EntityId e) {
    ensure_declared(e, end());
    auto found = decls_.find(std::to_underlying(e));
    if (found == decls_.end()) return std::nullopt;
    // The entity index records declarations while their item is being built.
    // Replay must read the parameter and default-argument handles from the committed item.
    for (const auto& [item, indexed] : found->second | std::views::reverse) {
      if (!item_cells_[item]) continue;
      auto declarations = w_->ins.seqs.elements(item_cells_[item]->value.decls);
      for (const auto& decl : declarations | std::views::reverse)
        if (decl.entity == indexed.entity && decl.kind == ast::DeclKind::function)
          return completed_declaration(decl);
    }
    return std::nullopt;
  }
  bool inline_declared(EntityId entity, u32 item) {
    ensure_declared(entity, item);
    const auto declarations = decls_.find(std::to_underlying(entity));
    return declarations != decls_.end() && std::ranges::any_of(declarations->second, [&](const auto& entry) {
      const auto& [point, declaration] = entry;
      return point <= item && (declaration.flags & sema::decl_flag::inline_);
    });
  }
  // The annotations of an entity in this translation unit after analyze_all(), in source order.
  // Distinct declarations contribute separate occurrences even when their constants are equal.
  std::vector<ast::DeclarationAnnotation> declaration_annotations(EntityId entity) const {
    std::vector<ast::DeclarationAnnotation> result;
    const auto found = decls_.find(std::to_underlying(entity));
    if (found == decls_.end()) return result;
    for (const auto& [item, declaration] : found->second) {
      for (const auto& annotation : w_->ins.seqs.elements(declaration.annotations))
        result.push_back({annotation.type, annotation.value, id(item), annotation.offset});
    }
    std::ranges::stable_sort(result, {}, [&](const ast::DeclarationAnnotation& annotation) {
      return std::pair{index(annotation.item), annotation.offset};
    });
    return result;
  }
  // What `analyze_all` has done with item `k` before it goes on to later items: its declaration
  // part and, for a class at namespace scope, its definition (`class_def`). A later item that asks
  // for it lazily (#947) sees what it would have seen after `analyze_all` reached it.
  // The class is completed only when it and its members precede every item being analysed, as
  // `analyze_all` would have completed it before going on.
  const Result<ast::ItemSema>& settle(u32 k) {
    const Result<ast::ItemSema>& r = item_sema(k);
    if (items_->items[k].kind != ItemKind::class_def || !in_global_scope(k) || class_cells_[k]) return r;
    const u32 last = last_member(k);
    if (std::ranges::all_of(running_, [&](u32 running) { return (running & ~class_def_key(0)) > last; })) class_def(k);
    return r;
  }
  // A previous definition of this entity in this TU ([basic.def.odr]). C language linkage
  // can make a definition in another namespace correspond without ordinary lookup finding it.
  bool function_defined_before(EntityId e, u32 item) {
    if (auto known = definitions_.find(std::to_underlying(e)); known != definitions_.end() && known->second < item)
      return true;
    const sema::EntityRec& r = w_->entities.rec(e);
    const std::string_view name = w_->ins.names.spelling(r.name);
    const std::string path = r.lang == LangLinkage::c ? "*" : enclosing_namespace_path(r.scope);
    ask(Probe::declares, name, path);
    for (auto [j, k] : named(name)) {
      if (j >= item) break;
      if (!Program::passes(*ix_, Probe::declares, path, j, k)) continue;
      const items::Item& it = items_->items[j];
      if (!in_global_scope(j) || it.kind != ItemKind::function) continue;
      DeclId id{ids_[j], ast::make_decl_ord(ast::DeclClass::syntactic, it.names[k].ordinal)};
      if (auto d = decl_sema(id); d && d->entity == e && (d->flags & sema::decl_flag::definition)) return true;
    }
    return false;
  }
  struct MemberDemand {
    u32 item;
    bool body = true;
    bool own = true;
    EntityId completing = EntityId::none;
    auto operator<=>(const MemberDemand&) const = default;
  };
  std::optional<ConstId> constant_value(EntityId e, u32 item, std::optional<MemberDemand> member_demand = {},
                                        std::optional<u32> diag_point = std::nullopt) {
    const u32 caller_item = item;
    item = complete_class_point(item);
    if (!diag_point && caller_item < item) diag_point = caller_item;
    if (const auto* r = w_->entities.find(e); r && r->kind == sema::EntityKind::template_parameter_object)
      return r->args.front().value;
    ensure_declared(e, item);
    variable_instance(e, item, std::nullopt, diag_point);
    if (!member_value(e, member_demand.value_or(MemberDemand{item}))) return std::nullopt;
    auto it = constants_.find(std::to_underlying(e));
    if (it == constants_.end() || it->second.first > item) return std::nullopt;
    return it->second.second;
  }

  // `function_ir(F)` for a function defined in an item before `item` ([expr.const]: a function
  // defined later is not defined at the point of evaluation).
  interp::Callee function_ir(EntityId f, u32 item, bool* diagnosed_failure = nullptr);
  // A closure type's record, published by the analysis of `item`, its lambda's
  // (docs/design/closures.md), with its implicit special members ([expr.prim.lambda.closure]/14).
  const sema::ClassRec& publish_class(EntityId c, sema::ClassRec r, u32 item, sema::Sema& context) {
    if (const sema::ClassRec* done = classes_.find(c)) return *done;
    // Its special-member facts come from its captures, before implicit members are appended.
    record_trivial_copyability(item, c, r, std::nullopt);
    special_members(item, c, r, nullptr, &context);
    return classes_.publish(c, std::move(r));
  }
  interp::Callee closure_ir(EntityId f, u32 item);
  // The closures of declaration parts (and of the generic lambdas instantiated in them) analysed
  // here, by member: their definition and the item and offset it is relative to (#338).
  struct DeclarationClosure {
    ast::ClosureDef def;
    u32 item;
    u32 begin;
    EntityId lazy_member = EntityId::none;
  };
  std::map<u32, DeclarationClosure> declaration_closures_;
  // A replayed class static initializer and the definitions it names.
  struct MemberInitializer {
    EntityId member;
    u32 item;
    ast::SeqId<ast::ClosureDef> closures;
    std::vector<sema::Demand> demands;
    bool type_only = false;
    bool native_closure_use = false;
    bool emits_closures() const { return !type_only || native_closure_use; }
  };
  std::deque<MemberInitializer> member_initializers_;
  const std::deque<MemberInitializer>& member_initializers() const { return member_initializers_; }
  void declaration_closures(ast::SeqId<ast::ClosureDef> closures, u32 item, u32 begin) {
    for (const ast::ClosureDef& c : w_->ins.seqs.elements(closures))
      for (EntityId f : {c.call, c.invoker, c.conversion})
        if (f != EntityId::none) declaration_closures_.insert_or_assign(std::to_underlying(f), DeclarationClosure{c, item, begin});
  }
  // Closures of alias template specializations and deferred member defaults (#1549, #2236):
  // each once, for constant evaluation and emission where something refers to them.
  struct ReplayedClosures {
    u32 item;
    ast::SeqId<ast::ClosureDef> closures;
  };
  std::deque<ReplayedClosures> replayed_closures_;
  std::set<EntityId> replayed_closure_types_;
  const std::deque<ReplayedClosures>& replayed_closures() const { return replayed_closures_; }
  void replayed_closures(ast::SeqId<ast::ClosureDef> closures, u32 item) {
    std::vector<ast::ClosureDef> fresh;
    for (const ast::ClosureDef& c : w_->ins.seqs.elements(closures))
      if (replayed_closure_types_.insert(c.closure).second) fresh.push_back(c);
    if (fresh.empty()) return;
    const auto seq = w_->ins.intern_seq(std::span<const ast::ClosureDef>(fresh));
    declaration_closures(seq, item, 0);
    replayed_closures_.push_back({item, seq});
  }
  void generated_closure_members(ast::SeqId<ast::ClosureDef> closures, u32 item, u32 begin) {
    for (const auto& c : w_->ins.seqs.elements(closures)) {
      const EntityId generated = c.flags & sema::closure_flag::generic_invoker ? c.invoker : c.conversion;
      if (generated != EntityId::none)
        declaration_closures_.try_emplace(std::to_underlying(generated), DeclarationClosure{c, item, begin});
    }
  }
  // A generic lambda's function call operator specialized ([temp.inst]): its body re-analysed
  // from the lambda's tokens with the arguments bound, an `Instance`; its type with the return
  // type deduced, none when it fails.
  struct GenericInst {
    sema::GenericClosure g;
    EntityId spec;
    QualType spec_type;
    std::vector<ast::TemplateArg> args;
    u32 point;
  };
  sema::FunctionTypeDeduction generic_instance(EntityId spec, const sema::GenericClosure* known, u32 point);

  // The function type a definition before `item` deduced for `f` ([dcl.spec.auto.general]/11).
  sema::FunctionTypeDeduction deduced_type(EntityId f, u32 item);
  // The deduction-guides for class template `t` declared at namespace scope before `item`
  // ([temp.deduct.guide]), their items analysed first.
  std::vector<sema::DeductionGuide> deduction_guides(EntityId t, u32 item) {
    if (!guide_items_) {
      guide_items_.emplace();
      for (u32 k = 0; k < items_->items.size(); ++k)
        if (!items_->items[k].deduction_guide.empty()) guide_items_->push_back(k);
    }
    const std::string_view name = w_->ins.names.spelling(w_->entities.rec(t).name);
    std::vector<sema::DeductionGuide> r;
    for (u32 k : *guide_items_) {
      if (k >= item) break;
      if (items_->items[k].deduction_guide != name || !in_global_scope(k)) continue;
      if (std::ranges::find(running_, k) != running_.end()) continue;
      item_sema(k);
      if (auto g = deduction_guides_.find(k); g != deduction_guides_.end() && g->second.templ == t)
        r.push_back(g->second.guide);
    }
    return r;
  }
  struct DeductionGuide {
    EntityId templ;
    sema::DeductionGuide guide;
  };
  std::map<u32, DeductionGuide> deduction_guides_;  // by guide item
  std::optional<std::vector<u32>> guide_items_;      // the items the splitter cut as deduction-guides
  std::optional<QualType> substitute_type_at(QualType type, const sema::Bindings& args, u32 point);
  // Normal form `c` with `args` substituted, its mappings' types looked up at `point`.
  std::optional<ConstId> substitute_constraint_at(ConstId c, const sema::Bindings& args, u32 point);
  // A class template member's bound requires-clause (`ast::VBoundConstraint`) substituted at
  // `point`, where the member is used ([temp.inst]/17): in order for its satisfaction, or as
  // subsumption compares it (`sema::Templates::substitute_member_constraint`). The first is kept,
  // as an atom's satisfaction is ([temp.constr.atomic]/3).
  std::optional<ConstId> bound_form(ConstId c, u32 point, bool satisfaction);
  std::map<ConstId, std::optional<ConstId>> bound_satisfaction_;
  std::map<ConstId, std::optional<ConstId>> bound_comparison_;
  // A namespace-scope variable as the interpreter sees it at `item`: its type and, if it is usable
  // in constant expressions, its value.
  std::optional<interp::GlobalVar> global(EntityId v, u32 item, std::optional<MemberDemand> member_demand = {},
                                          std::optional<u32> diag_point = std::nullopt) {
    const u32 caller_item = item;
    item = complete_class_point(item);
    if (!diag_point && caller_item < item) diag_point = caller_item;
    if (const auto* entity = w_->entities.find(v)) {
      // [expr.const]: a type_info object `typeid` designates is a specific object whose address
      // is constant and whose value is not usable in constant expressions.
      // Its record is opaque: nothing reads its members during constant evaluation.
      if (type_info_class_ && entity->kind != sema::EntityKind::function && std::ranges::contains(type_info_uses_, v))
        return interp::GlobalVar{*type_info_class_, std::nullopt, false,
                                 interp::ConstantRecordLayout{.size = 2 * u64(w_->target.pointer_size)}};
      if (entity->kind == sema::EntityKind::template_parameter_object)
        return interp::GlobalVar{entity->type, entity->args.front().value, true};
      if (entity->constant_object != ConstId::none)
        return interp::GlobalVar{entity->type, entity->constant_object, true};
    }
    // A static local: usable in constant expressions when constexpr, or const integral or
    // enumeration, and constant-initialized ([expr.const]); reading or writing another is not
    // constant.
    if (auto s = static_locals_.find(std::to_underlying(v)); s != static_locals_.end())
      return interp::GlobalVar{s->second.type, s->second.value, s->second.usable};
    variable_instance(v, item, std::nullopt, diag_point);
    std::optional<QualType> declared_type;
    if (auto d = declaration(v, item)) {
      if (d->kind != ast::DeclKind::variable) return std::nullopt;
      declared_type = d->type;
    } else if (const auto* entity = w_->entities.find(v);
               entity && entity->kind == sema::EntityKind::variable && entity->templ != EntityId::none) {
      // [expr.const], [temp.inst]/7: an undefined variable template specialization still has a
      // declared type (so taking its address is valid, and reading it reports "not usable in
      // constant expressions" rather than an internal IR error).
      const u32 key = std::to_underlying(v);
      if (!global_resolving_.insert(key).second) return std::nullopt;
      struct Resolving {
        std::set<u32>& active;
        u32 key;
        ~Resolving() { active.erase(key); }
      } resolving{global_resolving_, key};
      declared_type = specialization_type(v, item);
      if (!declared_type && !explicitly_specialized(v, item) && !choose_partial(v, item)) {
        if (auto pattern = declaration(entity->templ, item); pattern && pattern->kind == ast::DeclKind::variable) {
          const auto params = w_->ins.seqs.elements(pattern->template_params);
          const sema::u16 depth = params.empty() ? 0 : params.front().depth;
          sema::Bindings args = sema::Bindings::of(depth, entity->args);
          const EntityId owner = w_->entities.rec(entity->templ).scope;
          if (auto outer = class_args_.find(std::to_underlying(owner)); outer != class_args_.end()) {
            sema::Bindings all = outer->second;
            all.levels.resize(depth + 1);
            all.levels[depth] = args.levels[depth];
            args = std::move(all);
          }
          declared_type = substitute_type_at(pattern->type, args, item);
        }
      }
    }
    if (!declared_type) return std::nullopt;
    auto c = constant_value(v, item, member_demand, diag_point);
    QualType type = *declared_type;
    bool reference = false;
    if (w_->types.is_reference(type) && !w_->types.is_function(w_->types.referee(type))) {
      const sema::EntityRec& entity = w_->entities.rec(v);
      bool in_namespace = entity.scope == EntityId::none || w_->entities.rec(entity.scope).kind == sema::EntityKind::namespace_;
      if (in_namespace && entity.templ == EntityId::none) {
        type = w_->types.pointer(w_->types.referee(type));
        reference = true;
      }
    }
    return interp::GlobalVar{type, c, c.has_value(), std::nullopt, reference};
  }
  // The point the declarations seen from `item` reach: a function body in a member list is a
  // complete-class context ([class.mem.general]), where the members declared after it, and those of
  // the enclosing classes, are declared too. Only once the member list is complete: whether a
  // callee is defined is decided where the evaluation happens ([expr.const]).
  u32 complete_class_point(u32 item) const {
    if (item >= items_->items.size() || !items_->items[item].has_body() || !member_body_ready(item)) return item;
    u32 outer = items::none;
    for (u32 p = items_->items[item].parent; p != items::none && items_->items[p].kind == ItemKind::class_def;
         p = items_->items[p].parent)
      outer = p;
    if (outer == items::none) return item;
    u32 last = outer;  // the items are in preorder: a class's members follow it
    while (!items_->items[last].members.empty()) last = items_->items[last].members.back();
    return std::max(item, last);
  }
  bool is_constexpr(EntityId f, u32 item) {
    item = complete_class_point(item);
    if (auto constructor = dynamic_synthesized_.find(f); constructor != dynamic_synthesized_.end()) {
      const auto& synthesized = synth_[constructor->second];
      const EntityId owner = w_->entities.rec(f).scope;
      return synthesized.item < item && synthesized.kind == SpecialMember::default_constructor &&
             classes_.constexpr_dynamic_default(owner) && classes_.rec(owner).implicit_default_ctor == f;
    }
    if (auto copy = copy_assignments_.find(f); copy != copy_assignments_.end())
      return copy->second.definition.item <= item;
    if (auto equality = implicit_equalities_.find(f); equality != implicit_equalities_.end())
      return equality->second.definition.decl.flags & (sema::decl_flag::constexpr_ | sema::decl_flag::consteval_);
    // [dcl.fct.def.default]: a defaulted constructor is constexpr when it is constexpr-suitable.
    if (auto constructor = defaulted_constructors_.find(f); constructor != defaulted_constructors_.end())
      return constructor->second.definition.item <= item;
    // A specialization is as its template is declared, unless explicitly specialized ([temp.expl.spec]/14).
    if (EntityId t = w_->entities.rec(f).templ; t != EntityId::none && !explicitly_specialized(f, item)) f = t;
    auto d = declaration(f, item);
    return d && (d->flags & (sema::decl_flag::constexpr_ | sema::decl_flag::consteval_));
  }

  bool is_immediate_function(EntityId f, u32 item, bool checking_template_body = false) {
    const EntityId pattern = w_->entities.rec(f).templ;
    const bool instantiation = pattern != EntityId::none && !explicitly_specialized(f, item);
    const auto d = declaration(instantiation ? pattern : f, item);
    if (!d) return false;
    if (d->flags & sema::decl_flag::consteval_) return true;
    if (!instantiation || !(d->flags & sema::decl_flag::constexpr_)) return false;
    const std::size_t first = instance_order_.size();
    const auto* specialization = instance(f, item);
    // A template definition discards its queued demands. Keep the specializations
    // made by this probe available for semantic use without adding native roots.
    if (checking_template_body)
      for (const Instance* in : std::span(instance_order_).subspan(first)) pattern_probe_instances_.insert(in->spec);
    return specialization && (specialization->decl.flags & sema::decl_flag::consteval_);
  }

  // A default member initializer's tokens in the region ([class.mem.general]), retained for the
  // constructor or aggregate initialization that uses it.
  struct Dmi {
    u32 item = 0;
    u32 begin = 0;
    u32 end = 0;
    QualType type{};
    bool braced = false;
    bool invalid = false;
    sema::Construction form = sema::Construction::direct_list;
  };
  struct StaticLocal {
    QualType type;
    std::optional<ConstId> value;
    bool usable = false;  // in constant expressions ([expr.const])
  };
  std::map<u32, StaticLocal> static_locals_;  // by entity (`global`)
  void set_dmi(EntityId field, Dmi d) { dmis_[std::to_underlying(field)] = d; }
  // A class's base-clause ([class.derived.general]), recorded when its head is analysed.
  void set_bases(EntityId cls, std::vector<sema::BaseRec> bases) { class_bases_[std::to_underlying(cls)] = std::move(bases); }
  struct ClassBasePattern {
    ast::BaseSpec base;
    u32 begin = 0;
    u32 end = 0;
    bool replay = false;
    std::vector<sema::PackRef> packs;
  };
  std::optional<Dmi> dmi(EntityId field) const {
    auto it = dmis_.find(std::to_underlying(field));
    if (it == dmis_.end()) return std::nullopt;
    return it->second;
  }

  // The implicitly defined special members needed by the unit ([special]).
  enum class SpecialMember { destructor, copy_constructor, copy_assignment, move_constructor, default_constructor, move_assignment,
                             inheriting_constructor, equality };
  struct Synthesized {
    u32 item;  // the class's
    ast::DeclSema decl;
    SpecialMember kind;
  };
  const std::deque<Synthesized>& synthesized() const { return synth_; }
  // The class a synthesized function belongs to: its scope, or a friend `operator==`'s operand class.
  EntityId synthesized_class(const Synthesized& s) const {
    const EntityId scope = w_->entities.rec(s.decl.entity).scope;
    if (s.kind != SpecialMember::equality || (s.decl.flags & sema::decl_flag::member)) return scope;
    return w_->types.class_of(w_->types.referee(w_->types.rec(s.decl.type).params[0]));
  }
  // An implicit constructor of a dynamic class or a class containing one: emitted only where called.
  // A synthesized member of a dynamic class emitted only where something uses it: an implicit
  // constructor, or its destructor ([class.dtor]).
  bool emitted_on_use(EntityId member) const {
    if (dynamic_synthesized_.contains(member)) return true;
    const auto& entity = w_->entities.rec(member);
    const auto* owner = entity.kind == sema::EntityKind::destructor ? classes_.find(entity.scope) : nullptr;
    return owner && owner->dynamic;
  }
  // Its body, analysed on first use.
  const ast::BodySema& synthesized_body(std::size_t i);
  bool special_members(u32 item, EntityId cls, sema::ClassRec& rec, std::vector<engine::Diagnostic>* class_diags = nullptr,
                       sema::Sema* closure_context = nullptr, std::optional<u32> point = std::nullopt);
  // Marks the special members of class template specialization `cls` that their trailing
  // requires-clauses make ineligible ([special]/6), and reports a destructor that cannot be
  // selected ([class.dtor]/4).
  void eligible_special_members(u32 item, EntityId cls, sema::ClassRec& rec, u32 point);
  void declare_copy_assignment(u32 item, EntityId cls, sema::ClassRec& rec, bool user_move, bool implicit_move,
                               std::optional<u32> point);
  void defaulted_assignments(u32 item, EntityId cls, sema::ClassRec& rec, std::optional<u32> point);
  sema::CopyAssignment require_copy_assignment(EntityId f);
  Ex copy_assignment_body(sema::Sema& sm, EntityId cls, Ex source, bool representation_copy, bool move = false);
  // An object `e` of class `cls` as its direct base `index`, or as its virtual base `base`. A
  // class whose direct nonvirtual base is also a virtual base names each occurrence (#2511).
  Ex direct_base(sema::Sema& sm, EntityId cls, Ex e, u32 index);
  Ex virtual_base(sema::Sema& sm, EntityId cls, Ex e, EntityId base);
  static bool repeated_base(const sema::ClassRec& rec, EntityId base);
  Ex copy_from(sema::Sema& sm, Ex src, QualType t, bool move = false);
  Ex copy_constructor_body(sema::Sema& sm, EntityId cls, Ex source, Ex body, bool move);
  Ex copy_constructor_root(sema::Sema& sm, EntityId cls, const ast::DeclSema& decl, bool move);
  // Whether `f` is a constructor, destructor or assignment operator defaulted on its first
  // declaration: its definition is synthesized, not read from its item ([dcl.fct.def.default]).
  bool defaulted_special_member(EntityId f) const {
    const auto decl = member_decl(f);
    if (!decl || !defaulted_body(index(decl->item))) return false;
    const auto& entity = w_->entities.rec(f);
    return entity.kind == sema::EntityKind::constructor || entity.kind == sema::EntityKind::destructor ||
           (entity.kind == sema::EntityKind::function && w_->ins.names.spelling(entity.name) == "operator=");
  }
  std::optional<bool> defaulted_nonthrowing(EntityId f);
  bool synthesized_assignment(EntityId f) const { return copy_assignments_.contains(f); }

  // The type of `this` in a non-static member function ([expr.prim.this]): a pointer to its class,
  // with the function's cv-qualifiers.
  std::optional<QualType> this_type(const ast::DeclSema& f) {
    if (f.kind != ast::DeclKind::function || !(f.flags & sema::decl_flag::member) || (f.flags & sema::decl_flag::static_))
      return std::nullopt;
    EntityId c = w_->entities.rec(f.entity).scope;
    return w_->types.pointer(w_->types.add_cv(w_->types.class_type(c), w_->types.rec(f.type).fn_cv));
  }

  // ------------------------------------------------------------ instantiation (#88)

  // What instantiating a function template specialization analyses its template's body with
  // (ast.md §6.4 as amended by #88): the specialization's declaration, and the arguments bound to
  // the template's parameters.
  struct Instantiation {
    ast::DeclSema decl;
    sema::Bindings args;
  };
  // The bodies being analysed, innermost last: each function's item and its instantiation, which a
  // generic lambda defined there and specialized there is instantiated in.
  struct Running {
    EntityId function;
    u32 item;
    std::optional<Instantiation> inst;
  };
  std::vector<Running> running_bodies_;
  std::map<u32, sema::GenericClosure> generic_defs_;  // generic lambdas defined so far, by operator
  // What instantiating a class template specialization analyses each member item with: the
  // specialization, and the arguments bound to the template's parameters.
  struct ClassInstantiation {
    EntityId spec;
    sema::Bindings args;
    u32 point;  // the item whose demand instantiates it ([temp.point])
  };
  // Static data members of class templates ([temp.inst]/3). The template's analysis records where
  // each in-class initializer ends; a specialization declares the member and skips it
  // (`lazy_member`); its value is instantiated on first use (`member_value`). A native use
  // retains the storage and the initializer's native dependencies.
  struct StaticInitializer {
    u32 end;
    bool dependent_layout;
  };
  void set_static_initializer(u32 item, u32 ordinal, StaticInitializer initializer) {
    static_initializers_[{item, ordinal}] = initializer;
  }
  std::optional<StaticInitializer> static_initializer(u32 item, u32 ordinal) {
    item_sema(item);  // the template's analysis records it
    auto it = static_initializers_.find({item, ordinal});
    if (it == static_initializers_.end()) return std::nullopt;
    return it->second;
  }
  struct LazyMember {
    u32 item;
    u32 ordinal;
    ClassInstantiation inst;
    bool dependent_layout;
    enum class State : u8 { pending, running, done } state = State::pending;
    std::optional<std::size_t> initializer = std::nullopt;
  };
  void lazy_member(EntityId e, u32 item, u32 ordinal, const ClassInstantiation& inst, bool dependent_layout) {
    lazy_members_.try_emplace(std::to_underlying(e), LazyMember{item, ordinal, inst, dependent_layout});
  }
  bool is_lazy_member(EntityId e) const { return lazy_members_.contains(std::to_underlying(e)); }
  bool member_value(EntityId e, MemberDemand demand);
  bool use_member(EntityId e, MemberDemand demand, bool unevaluated) {
    auto it = lazy_members_.find(std::to_underlying(e));
    if (it == lazy_members_.end() || (unevaluated && it->second.dependent_layout)) return true;
    retain_member(e);
    return member_value(e, demand);
  }
  void retain_member(EntityId e) {
    if (!used_member(e)) used_members_.push_back(e);
  }
  bool used_member(EntityId e) const { return std::ranges::contains(used_members_, e); }
  std::optional<std::size_t> member_initializer_index(EntityId e) const {
    if (auto found = lazy_members_.find(std::to_underlying(e)); found != lazy_members_.end())
      return found->second.initializer;
    return std::nullopt;
  }
  bool emits_lazy_member(EntityId e) const {
    const auto i = member_initializer_index(e);
    return i && !member_initializers_[*i].type_only;
  }
  // Whether a member's initializer was instantiated and gave no value: its error was reported.
  bool member_failed(EntityId e) const {
    auto it = lazy_members_.find(std::to_underlying(e));
    return it != lazy_members_.end() && it->second.state == LazyMember::State::done && !has_constant(e) &&
           !member_inits_.contains(std::to_underlying(e));
  }
  // A used member's initial value, which a member not usable in constant expressions has too.
  void set_member_init(EntityId e, ConstId v) { member_inits_[std::to_underlying(e)] = v; }
  ConstId member_init(EntityId e) const {
    auto it = member_inits_.find(std::to_underlying(e));
    return it == member_inits_.end() ? ConstId::none : it->second;
  }
  // A template's static data member whose value depends on its arguments ([temp.dep.constexpr]).
  void value_dependent_member(EntityId e) { value_dependent_members_.insert(std::to_underlying(e)); }
  bool is_value_dependent_member(EntityId e) const { return value_dependent_members_.contains(std::to_underlying(e)); }
  // `instantiate_fn(spec, END)` (query-engine.md §B6.2): the template's definition item, the
  // specialization's declaration and its body. `failed` when the template's definition had
  // errors already: nothing more is said about it.
  struct Instance {
    EntityId spec;
    u32 item;
    ast::DeclSema decl;
    Result<ast::BodySema> body;
    bool failed = false;
    // A generic lambda operator's: the instantiation of the function its lambda is in, if any.
    std::optional<Instantiation> enclosing{};
    // A generic lambda operator's whose lambda is in a declaration part: that part's offset in the
    // item, where otherwise the body part is meant (`GenericClosure::part`).
    std::optional<u32> part{};
    // Where the body's part begins in `it`, its item.
    u32 body_offset(const items::Item& it) const { return part.value_or(it.body_begin - it.begin); }
  };
  // The instance of a specialization, instantiated on first request; none when its template has
  // no definition, or the instantiations nest too deeply ([temp.inst]/16).
  const Instance* instance(EntityId spec, u32 point);
  const Instance* return_deduction_failure(const engine::Diagnostic& diagnostic) const {
    if (diagnostic.id != sema::diag_id(Diag::auto_undeduced_dependency)) return nullptr;
    const auto& entity = diagnostic.args[1];
    const auto origin = instance_index_.find(static_cast<u32>(entity.raw));
    if (origin == instance_index_.end()) return nullptr;
    const auto& instance = instances_[origin->second];
    if (w_->ins.entities.fp(instance.spec) != entity.fp || sema::no_errors(instance.body.diags)) return nullptr;
    return &instance;
  }
  // What instantiating a variable template specialization analyses its template's declaration
  // with: the specialization, and the arguments bound to the template's parameters.
  struct VarInstantiation {
    EntityId spec;
    sema::Bindings args;
    u32 point;  // the item whose demand instantiates it ([temp.point])
    std::optional<ast::DeclSema> primary;  // the current item's written declaration, if it is the primary
    // A static data member of a class template specialization defined outside the class: the
    // declaration the class's instantiation made (`variable_instance`, [temp.static]).
    std::optional<ast::DeclSema> member = std::nullopt;
  };
  // `instantiate_var(spec)` ([temp.inst]/7): the declaration of a variable template specialization,
  // its initializer analysed and evaluated with the arguments bound; none if `v` is no such
  // specialization, or its template is not defined before `point`.
  struct VarInstance;
  const VarInstance* variable_instance(EntityId v, u32 point, std::optional<QualType> potential_constant_type = std::nullopt,
                                       std::optional<u32> diag_point = std::nullopt);
  // The variable template specializations instantiated, in order: their item and record.
  struct VarInstance {
    EntityId spec;
    u32 item;
    Result<ast::ItemSema> cell;
    bool diagnosed_failure = false;
  };
  const std::deque<VarInstance>& variable_instances() const { return var_instances_; }
  std::optional<QualType> completed_static_member_array(EntityId v, u32 point) {
    if (const auto decl = declaration(v, point);
        decl && w_->types.is_array(decl->type) && w_->types.rec(decl->type).bound_value != ConstId::none)
      return decl->type;
    if (const auto* instance = variable_instance(v, point))
      for (const auto& decl : w_->ins.seqs.elements(instance->cell.value.decls))
        if (decl.entity == v) return decl.type;
    return std::nullopt;
  }
  bool variable_instantiation_failed(EntityId v, u32 point) const {
    if (const auto a = ambiguous_.find(std::to_underlying(v)); a != ambiguous_.end() && a->second <= point) return true;
    const auto it = var_index_.find(std::to_underlying(v));
    if (it == var_index_.end()) return false;
    const VarInstance& in = var_instances_[it->second];
    return in.item < point && in.diagnosed_failure;
  }
  // The members of class template specializations analysed, in order: (member item, specialization)
  // and the member's record for that specialization ([temp.inst]/3).
  struct MemberInstance {
    u32 item;
    EntityId spec;
    const Result<ast::ItemSema>* cell;
  };
  std::vector<MemberInstance> member_instances() const {
    std::vector<MemberInstance> r;
    for (const auto& key : class_member_order_)
      r.push_back({key.first, EntityId(key.second), &class_member_cells_.at(key)});
    return r;
  }
  // A class's members, from its member items' records (`class_def` and `instantiate_class`).
  struct ClassContent {
    std::vector<ast::MemberRec> members;
    std::vector<sema::FieldRec> fields;
    std::vector<sema::UnnamedBitFieldRec> unnamed_bit_fields;
    std::vector<sema::MemberDeclRec> statics;
    std::vector<sema::NestedType> nested;
    std::vector<sema::NestedType> alias_templates;
    std::vector<EntityId> friends;
    std::vector<ast::MemberRec> adl_friends;
    // The member using-declarations' items, with the access in effect there ([namespace.udecl]/16).
    std::vector<std::pair<u32, ast::Access>> usings;
    bool unapplied_field_layout = false;
  };
  ClassContent class_content(u32 item, const std::function<const ast::ItemSema&(u32)>& sema_of);
  // The base member functions the using-declarations `usings` of class `cls` introduce
  // ([namespace.udecl]), into `rec.introduced`, once `rec.members` has its own declarations.
  void introduce_members(EntityId cls, sema::ClassRec& rec, std::span<const std::pair<u32, ast::Access>> usings);
  // Whether member function types `own` and `base` have the same parameter-type-list,
  // cv-qualifier and ref-qualifier ([basic.scope.scope]/4, [namespace.udecl]/11).
  bool corresponding_signatures(QualType own, QualType base) const;
  // Whether member templates `own` and `base` have equivalent template-heads ([temp.over.link]/6),
  // as far as their parameters' kinds, packs, depths and non-type parameters' types tell.
  bool equivalent_heads(EntityId own, EntityId base);
  bool class_assertion(u32 member) const {
    return r_->tokens[items_->items[member].declaration_begin()].kind == lex::Tk::kw_static_assert;
  }
  bool valid_class_assertion(const Result<ast::ItemSema>& member) const;
  sema::PeerVirtualLayout peer_virtual_layout(u32 item, EntityId cls, const sema::ClassRec& rec,
                                             std::span<const ast::MemberRec> members);
  EntityId peer_automatic_primary_base(u32 item, EntityId cls, const sema::ClassRec& rec,
                                       std::span<const ast::MemberRec> members);
  // The general single-inheritance layout of a polymorphic class outside the peer profiles (#309).
  std::optional<sema::VirtualBaseLayout> virtual_base_layout(const sema::ClassRec& rec);
  std::optional<sema::DynamicClass> dynamic_class(u32 item, EntityId cls, const sema::ClassRec& rec,
                                                 std::span<const ast::MemberRec> members,
                                                 std::vector<engine::Diagnostic>* diags);
  // A class with virtual bases: its vcall entries' and table group's final overriders (#1780).
  // False, with a diagnostic, for a function with more than one final overrider.
  // With no output table, check the final overriders from the class hierarchy alone.
  bool virtual_group(u32 item, EntityId cls, const sema::ClassRec& rec, sema::DynamicClass* out,
                     std::vector<engine::Diagnostic>* diags);
  // The vcall entries of a dynamic class (Itanium C++ ABI §2.5.3).
  std::vector<sema::VcallEntry> vcall_entries(const sema::ClassRec& rec, const sema::DynamicClass& out);
  // [class.virtual]/2: the two virtual functions have the same name, parameter-type-list,
  // cv-qualification and ref-qualifier (a conversion function, also the same type).
  bool same_virtual_signature(EntityId a, EntityId b) const;
  // Its implicit default and copy constructors, which install the vptr ([class.cdtor]).
  void dynamic_special_members(u32 item, EntityId cls, sema::ClassRec& rec);
  // What makes a defined polymorphic class, or one containing such objects, a dynamic one: its
  // final overriders, its table's layout and its implicit constructors.
  void complete_virtual_members(u32 item, EntityId cls, sema::ClassRec& rec, std::span<const ast::MemberRec> members,
                                bool member_declarations_valid, std::vector<engine::Diagnostic>* diags = nullptr);
  void pure_final_overriders(sema::ClassRec& rec, EntityId cls);
  void diagnose_abstract_static_self_members(const sema::ClassRec& rec, EntityId cls,
                                             std::vector<engine::Diagnostic>& diags);
  std::optional<ast::DeclSema> member_declaration(EntityId member);
  ast::DeclSema implicit_constructor_declaration(EntityId cls, bool copy, bool nonthrowing, bool const_source);
  EntityId synthesize_constructor(u32 item, EntityId cls, bool copy, bool nonthrowing, bool const_source);
  // [class.inhctor.init]: the constructor of `cls` that inherits `origin` along the selected
  // paths, declared on first use with the original constructor's function type.
  EntityId inheriting_constructor(EntityId cls, EntityId origin, std::span<const std::vector<EntityId>> paths, QualType type);
  // Whether the inheriting constructor `ctor` is ill-formed: its definition, analysed now, has an
  // error, such as a member with no default constructor. Its use reports it, so the definition's
  // own diagnostics, which have no location of their own, are dropped.
  bool inheriting_constructor_deleted(EntityId ctor) {
    const auto found = defaulted_constructors_.find(ctor);
    if (found == defaulted_constructors_.end()) return false;
    defaulted_constructor_body(found->second);
    auto& body = *found->second.body;
    if (body.value.tree != NodeId::none) return false;
    body.diags.clear();
    return true;
  }
  struct InheritedConstructor {
    EntityId origin;
    std::map<EntityId, EntityId> direct_bases;
    std::map<EntityId, EntityId> virtual_bases;
  };
  std::map<std::pair<EntityId, EntityId>, EntityId> inheriting_ctors_;  // by (class, original constructor)
  std::map<EntityId, InheritedConstructor> inherited_ctor_targets_;      // by inheriting constructor
  // The constructor a base declares that `ctor` inherits, through bases that inherit it in
  // turn, or none: what its name encodes (Itanium C++ ABI §5.1.4.3).
  EntityId inherited_constructor_origin(EntityId ctor) const {
    const auto found = inherited_ctor_targets_.find(ctor);
    return found == inherited_ctor_targets_.end() ? EntityId::none : found->second.origin;
  }
  // A base-object inheriting constructor omits user parameters when its inherited constructor
  // initializes a morally virtual base (Itanium C++ ABI §3.3.2).
  bool inheriting_constructor_omits_parameters(EntityId ctor) const {
    const auto found = inherited_ctor_targets_.find(ctor);
    return found != inherited_ctor_targets_.end() && !found->second.virtual_bases.empty();
  }
  // The implicit default constructor of a class with a default member initializer of class type,
  // defined as a defaulted one is, on first use (#118).
  void default_member_constructor(u32 item, EntityId cls, sema::ClassRec& rec);
  void validate_dynamic_constructors(sema::ClassRec& rec);
  bool default_initializes(const Synthesized& s, u32 point);
  ast::BodySema synthesize_body(const Synthesized& s, std::optional<u32> point);
  // A specialization's implicit default constructor runs default member initializers analysed for
  // it: what they demand and say, by `synth_` index.
  std::map<std::size_t, std::pair<std::vector<sema::Demand>, std::vector<engine::Diagnostic>>> synth_results_;
  std::map<EntityId, std::size_t> dynamic_synthesized_;  // synthesized constructors by entity: their `synth_` index
  // A complete class's size, or with `alignment` its alignment, as sema lays it out (`sizeof`,
  // `alignof`).
  std::optional<u64> class_size(EntityId cls, bool alignment = false);
  // Its direct bases' offsets, in declaration order (`ast::record_layout`).
  std::optional<std::vector<u64>> base_offsets(EntityId cls);
  // Its virtual bases' offsets, in `VirtualBaseLayout::virtual_bases` order (Itanium C++ ABI §2.4).
  std::optional<std::vector<u64>> virtual_base_offsets(EntityId cls);
  // Its layout as sema computes it for `sizeof`.
  std::optional<ast::RecordLayout> laid_out(EntityId cls);
  // The implicitly defined default constructor's body ([class.default.ctor]/4).
  ast::BodySema implicit_default_constructor_body(const Synthesized& s);
  // `instantiate_class(spec)` ([temp.inst]/2, §B6.2): the class record of a class template
  // specialization, its member items analysed with the arguments bound, built whole and then
  // published; none when the template has no definition before `item`, or for a dependent one.
  const sema::ClassRec* instantiate_class(EntityId spec, u32 point);
  const sema::ClassRec* instantiate_member_class(EntityId cls, u32 point);
  // The item defining member class `cls` of a class template specialization outside the class
  // template, through its primary's current instantiation ([temp.mem.class]), if one precedes `point`.
  std::optional<u32> out_of_class_member_class(EntityId cls, u32 point);
  // The item defining member class template `templ` of a class template specialization outside
  // the class template, through its primary's current instantiation ([temp.mem]/1), if one
  // precedes `point`.
  std::optional<u32> out_of_class_member_template(EntityId templ, u32 point);
  // Whether `c` is the current instantiation of a class template's primary definition ([temp.dep.type]/1).
  bool primary_current_instantiation(EntityId c) const {
    const sema::EntityRec& r = w_->entities.rec(c);
    if (r.kind != sema::EntityKind::class_ || r.templ == EntityId::none) return false;
    const auto t = class_templates_.find(std::to_underlying(r.templ));
    if (t == class_templates_.end()) return false;
    const auto e = class_entities_.find(t->second);
    return e != class_entities_.end() && e->second == c;
  }
  const sema::ClassRec* replay_class(EntityId spec, u32 item, u32 point,
                                     std::span<const ast::TemplateParamSema> params, const sema::Bindings& args);
  bool instantiate_base(EntityId spec, const ClassBasePattern& pattern, u32 item, u32 point,
                        std::span<const ast::TemplateParamSema> params, const sema::Bindings& args,
                        std::vector<sema::BaseRec>& out);
  // The member of a class template specialization a member function entity is, if it is one:
  // its pattern's item and the specialization.
  struct MemberOf {
    u32 item;
    EntityId spec;
  };
  std::map<u32, MemberOf> member_patterns_;
  // The specialization whose declaration of a friend function template it does not define
  // (`friend_function_template`) argument-dependent lookup reads, by entity: the first's.
  std::map<u32, MemberOf> befriended_templates_;
  std::map<EntityId, std::vector<sema::BaseRec>> instantiating_bases_;  // the direct bases of each specialization whose members are being analysed
  // `definitions`: the definitions by member entity of the current instantiation, its member
  // functions' or (`static_member_definitions_`) its static data members'.
  std::optional<u32> out_of_class_definition(EntityId spec, MemberOf of, const std::map<u32, u32>* definitions = nullptr);
  // `template<class T> int X<T>::n = 5;` ([temp.static]): by the current instantiation's static
  // data member entity, its definition outside the class, analysed for each specialization that
  // uses the member (`variable_instance`).
  std::map<u32, u32> static_member_definitions_;
  // A class template specialization's record of its member item `m`, analysed already.
  const ast::ItemSema& class_member_sema(u32 m, EntityId spec) {
    return class_member_cells_.at(std::pair(m, std::to_underlying(spec))).value;
  }
  bool require_enum_definition(EntityId e, u32 point);

  // The end of the translation unit (§B6.2): every specialization whose definition a cell
  // requires is instantiated, in order of first demand, and so are those its instance requires.
  void instantiate_all(u32 first = 0);
  void check_delegation_cycles(u32 first, u32 group_end);
  void instantiate_variable_demands(std::span<const sema::Demand> demands, u32 point);
  void references(NodeId n, std::vector<EntityId>& out) const;
  void references(ConstId value, std::vector<EntityId>& out) const;
  void part_references(NodeId root, ast::SeqId<ast::ClosureDef> closures, std::vector<EntityId>& out) const;
  void check_type_only_instances(const std::set<u32>& native);
  bool has_type_only_instances() const {
    return !type_only_instances_.empty() || std::ranges::any_of(member_initializers_, &MemberInitializer::type_only);
  }
  void mark_type_only_instances(std::size_t first_function, std::size_t first_variable, std::size_t first_member);
  std::span<const Instance* const> instances() const { return instance_order_; }
  bool emits_instance(EntityId spec) const {
    return !type_only_instances_.contains(spec) && !pattern_probe_instances_.contains(spec);
  }
  // Every specialization whose definition the unit requires, in order of first demand.
  std::span<const EntityId> required() const { return required_; }
  std::span<const EntityId> implicit_allocation_functions() const { return implicit_allocation_functions_; }
  // The C library functions the unit's builtins call (`World::library_function`), in order of first use.
  std::span<const EntityId> library_functions() const { return library_functions_; }
  std::span<const EntityId> template_parameter_objects() const { return template_parameter_objects_; }
  // The type_info objects and the runtime function `typeid` expressions name, in order of first use.
  std::span<const EntityId> type_info_uses() const { return type_info_uses_; }
  // The calls of a template's body that were dependent at its definition, by the template's item
  // ([temp.dep.candidate]); its instantiations add argument-dependent lookup to them.
  // Whether a call of the templated body of `item` at `offset` was dependent, read from the
  // body's analysis (ast.md §6.4).
  bool dependent_call(u32 item, u32 offset, u32 part = 1) {
    const ast::SeqId<u32> list =
        part == 0 ? item_sema(item).value.dependent_calls : analyze_body(item).value.dependent_calls;
    for (u32 o : w_->ins.seqs.elements(list))
      if (o == offset) return true;
    return false;
  }
  // The pack expansions of a templated definition's part (0 its declaration part, 1 its body), read
  // from that part's analysis (ast.md §6.4), for the instantiations that read their patterns once
  // per element. A cache of the values.
  const std::vector<sema::Expansion>* expansions(u32 item, u32 part) {
    auto key = std::pair(item, part);
    if (auto it = expansions_.find(key); it != expansions_.end()) return it->second.empty() ? nullptr : &it->second;
    ast::SeqId<ast::ExpansionRec> list = part == 0 ? item_sema(item).value.expansions : analyze_body(item).value.expansions;
    std::vector<sema::Expansion> out;
    for (const ast::ExpansionRec& e : w_->ins.seqs.elements(list)) {
      sema::Expansion x{e.begin, e.end, {}};
      for (const ast::PackRefRec& r : w_->ins.seqs.elements(e.packs)) x.packs.push_back({r.depth, r.index, r.fn});
      out.push_back(std::move(x));
    }
    auto& v = expansions_[key] = std::move(out);
    return v.empty() ? nullptr : &v;
  }
  // Whether the body of `item` is a template's definition or a member of one: a pattern.
  bool templated_body(u32 item) {
    const ast::ItemSema& is = item_sema(item).value;
    bool templ = w_->ins.seqs.size(is.decls) > 0 && w_->ins.seqs.size(w_->ins.seqs.at(is.decls, 0).template_params) > 0;
    return templ || !enclosing_heads(item).empty();
  }
  std::map<std::pair<u32, u32>, std::vector<sema::Expansion>> expansions_;
  u32 end() const { return static_cast<u32>(items_->items.size()); }
  const u32 instantiation_limit;  // [temp.inst]/16 ([implimits]: at least 1024)
  // Whether an instantiation `depth` deep may not begin: the limit; reported once, at item `k`. The
  // stack is guarded in the parse of each instantiation's body (`Parser::deep_enough`, #187).
  // `offset`: where in item `k` to report it.
  bool too_deep(std::size_t depth, u32 k, u32 offset = 0) {
    if (depth < instantiation_limit) return false;
    if (!depth_reported_)
      end_diags_.push_back({engine::Loc{std::to_underlying(id(k)), offset}, sema::diag_id(sema::Diag::instantiation_depth),
                            {engine::diag_arg(instantiation_limit)}});
    depth_reported_ = true;
    return true;
  }
  bool instantiation_gave_up() const { return depth_reported_; }

  // Every item and body analysed, in item order; the diagnostics of each cell in order.
  void analyze_all() { analyze_group(0, static_cast<u32>(items_->items.size())); }
  // `analyze_all` for the items [first, end) alone, a top-level item and its members: the others
  // are analysed only as these ask (#947).
  void analyze_group(u32 first, u32 end) {
    for (u32 k = first; k < end; ++k) {
      // Members of a class or namespace wait for those (M2); the enclosing item was diagnosed.
      if (!in_global_scope(k)) continue;
      const auto& item = item_sema(k);
      const bool ordinary = !templated_body(k);
      if (ordinary && sema::no_errors(item.diags)) instantiate_variable_demands(item.demands, k);
      if (items_->items[k].kind == ItemKind::class_def) complete_class_items(k);
      if (items_->items[k].has_body() && items_->items[k].kind == ItemKind::function) {
        const auto& body = analyze_body(k);
        if (ordinary && sema::no_errors(body.diags)) instantiate_variable_demands(body.demands, k);
      }
    }
    const bool reported = depth_reported_;
    instantiate_all(first);
    check_delegation_cycles(first, end);
    depth_reported_at_end_ = !reported && depth_reported_;
  }
  // Whether the instantiation-depth limit was first reached by the END worklist (instantiate_all)
  // rather than while the items were analysed (#993).
  bool depth_reported_at_end() const { return depth_reported_at_end_; }
  // Whether a class of the unit can need virtual support (sema::Questions).
  bool may_have_virtual_layouts() const { return may_have_virtual_layouts_; }
  // An item at namespace scope: in no class, whichever namespaces enclose it.
  bool in_global_scope(u32 k) const { return !in_class_[k]; }
  bool in_module_purview(u32 k) const {
    return ix_->module_declaration != items::none && k > ix_->module_declaration;
  }
  std::string_view module_name(u32 k) const {
    return in_module_purview(k) ? std::string_view(ix_->module_name) : std::string_view{};
  }
  bool is_module_interface(u32 k) const { return in_module_purview(k) && ix_->interface_unit; }
  bool is_module_partition(u32 k) const { return in_module_purview(k) && !ix_->module_partition.empty(); }
  bool exported(u32 k) const {
    for (; k != items::none; k = items_->items[k].parent)
      if (r_->tokens[items_->items[k].declaration_begin()].kind == lex::Tk::kw_export) return true;
    return false;
  }
  const Index& index_facts() const { return *ix_; }
  // A member of an ordinary class ([class.mem]): every class enclosing item `k` is a named or
  // unnamed class defined at namespace scope or in such a class, with no template-head and no
  // specialization (#306).
  bool ordinary_class_member(u32 k) const {
    u32 p = items_->items[k].parent;
    if (p == items::none || items_->items[p].kind != ItemKind::class_def) return false;
    for (; p != items::none && items_->items[p].kind == ItemKind::class_def; p = items_->items[p].parent)
      if (items_->items[p].template_depth || items_->items[p].specialization) return false;
    return p == items::none || !in_class_[p];
  }
  // The class item `k`'s definition, then its nested classes' ([class.nest]), then the members'
  // function bodies: complete-class contexts of every enclosing class ([class.mem.general]/8).
  void complete_class_items(u32 k) {
    class_def(k);
    for (u32 m : items_->items[k].members)
      if (nested_class_def(m) && class_entity(m) != EntityId::none) class_def(m);
    for (u32 m : items_->items[k].members) {
      if (items_->items[m].kind == ItemKind::function && items_->items[m].has_body()) analyze_body(m);
      else if (nested_class_def(m) && class_entity(m) != EntityId::none) complete_class_items(m);
    }
  }
  // An in-class definition of a non-template member class, named or unnamed ([class.nest]).
  bool nested_class_def(u32 k) const {
    const items::Item& it = items_->items[k];
    return it.kind == ItemKind::class_def && !it.template_depth && !it.specialization &&
           it.parent != items::none && items_->items[it.parent].kind == ItemKind::class_def;
  }
  // An in-class definition of a member class template ([temp.mem]/1), not a specialization.
  bool member_class_template(u32 k) const {
    const items::Item& it = items_->items[k];
    return it.kind == ItemKind::class_def && it.template_depth == 1 && !it.specialization &&
           it.parent != items::none && items_->items[it.parent].kind == ItemKind::class_def &&
           local_class_item(k) == items::none;
  }
  // An in-class definition of a named, non-template member class ([class.nest]).
  bool named_nested_class(u32 k) const {
    return nested_class_def(k) && items_->items[k].unnamed_type_ordinal == items::none;
  }
  // [dcl.typedef]: an unnamed class's linkage-name restrictions apply recursively to its
  // member classes, but do not extend to a class local to a member function body.
  bool typedef_linkage_class(u32 item, bool only_member_classes = true) const {
    for (; item != items::none; item = items_->items[item].parent) {
      const auto& source = items_->items[item];
      if (source.kind != ItemKind::class_def && only_member_classes) return false;
      if (source.kind == ItemKind::class_def && source.typedef_linkage_name != items::none) return true;
    }
    return false;
  }
  // What analysis reached, without analysing more (#170): an item's semantics and its body, if
  // analysed.
  const ast::ItemSema* analysed_item(u32 k) const { return item_cells_[k] ? &item_cells_[k]->value : nullptr; }
  std::span<const std::pair<u32, u32>> applied_alignment_specifiers(u32 item) const {
    if (const auto field = field_alignment_specifiers_.find(item); field != field_alignment_specifiers_.end())
      return field->second;
    if (const auto templ = class_template_alignments_.find(item); templ != class_template_alignments_.end())
      return templ->second.specifiers;
    const auto found = class_alignments_.find(item);
    if (found == class_alignments_.end()) return {};
    return found->second.specifiers;
  }
  const ast::BodySema* analysed_body(u32 k) const { return body_cells_[k] ? &body_cells_[k]->value : nullptr; }
  bool has_direct_instantiation_site(Fp128 specialization) const {
    return direct_instantiation_sites_.contains(specialization);
  }
  std::vector<engine::Diagnostic> diagnostics() const { return diagnostics(0, static_cast<u32>(items_->items.size())); }
  // Those of a group (#947): its items' cells, and every instance and END check its Program made
  // (another group making the same one reports the same diagnostics).
  std::vector<engine::Diagnostic> diagnostics(u32 first, u32 end) const {
    std::vector<engine::Diagnostic> r;
    for (u32 k = first; k < end; ++k) {
      if (item_cells_[k]) r.insert(r.end(), item_cells_[k]->diags.begin(), item_cells_[k]->diags.end());
      if (class_cells_[k]) r.insert(r.end(), class_cells_[k]->diags.begin(), class_cells_[k]->diags.end());
      if (body_cells_[k]) r.insert(r.end(), body_cells_[k]->diags.begin(), body_cells_[k]->diags.end());
    }
    // A class template specialization's member declarations', then each function instance's, in
    // the template's tokens (ast.md §6.4), in order of instantiation.
    for (const auto& key : class_member_order_) {
      const auto& cell = class_member_cells_.at(key);
      r.insert(r.end(), cell.diags.begin(), cell.diags.end());
    }
    for (const Instance* in : instance_order_) {
      const auto sites = instantiation_sites_.find(in->spec);
      std::span<const engine::Diagnostic> pattern;
      if (in->part && item_cells_[in->item]) pattern = item_cells_[in->item]->diags;
      else if (body_cells_[in->item]) pattern = body_cells_[in->item]->diags;
      for (auto diagnostic : in->body.diags) {
        // A warning already reported at the definition does not need an instantiation note.
        if (std::ranges::contains(pattern, diagnostic) &&
            sema::no_errors(std::span(&diagnostic, 1)))
          continue;
        if (w_->entities.rec(in->spec).templ != EntityId::none || sites != instantiation_sites_.end()) {
          diagnostic.specialization = w_->ins.entities.fp(in->spec);
          if (sites != instantiation_sites_.end()) diagnostic.demand_sites = sites->second;
        }
        r.push_back(std::move(diagnostic));
      }
    }
    for (const VarInstance& v : var_instances_) r.insert(r.end(), v.cell.diags.begin(), v.cell.diags.end());
    r.insert(r.end(), end_diags_.begin(), end_diags_.end());
    // Local-class members can be analysed after the enclosing block has finished.
    std::erase_if(r, [&](const auto& d) {
      if (return_deduction_failure(d)) return true;
      return d.id == sema::diag_id(Diag::unused_local) && used_outer_locals_.contains({d.at.item, d.at.offset});
    });
    std::ranges::stable_sort(r, {}, [&](const engine::Diagnostic& d) {
      return std::pair(index(ItemId(d.at.item)), d.at.offset);
    });
    return r;
  }

  // The file and byte offset of a diagnostic's location (ast.md §8.3, steps 1–3); a macro's
  // token is where it was expanded. Only for a region with its locations: the pipeline analyses
  // `PpTokens`, which has none, and places messages in `TuFront` (#947).
  pp::TokLoc site(engine::Loc at) const
    pre(!r_->locs.empty())
  {
    return r_->site(token(at));
  }
  // The region token of a diagnostic's location.
  u32 token(engine::Loc at) const {
    const items::Item& it = items_->items[index(ItemId(at.item))];
    return std::min<u32>(it.begin + at.offset, static_cast<u32>(r_->tokens.size() - 1));
  }
  u32 presumed_line(engine::Loc at) const { return r_->presumed_lines.at(token(at)); }
  sema::PresumedSource presumed_source(engine::Loc at) const {
    const auto i = token(at);
    const auto site = r_->presumed_sites.at(i);
    return {r_->presumed_files.at(site.file), r_->presumed_lines.at(i), site.column};
  }
  // The byte offset in its file of a diagnostic's location.
  u32 byte_offset(engine::Loc at) const { return site(at).offset; }

  // Spells a diagnostic argument: a name, a type, an integer, a string literal or why evaluation failed.
  std::string spell(char how, u64 raw) const {
    if (how == 'n') return std::string(w_->ins.names.spelling(ast::NameId(u32(raw))));
    if (how == 'r') return sema::spell_reason(raw);
    if (how == 'i') {
      const auto& value = w_->ins.values.get<ast::VInt>(ConstId(u32(raw)));
      const bool negative = ast::is_signed(w_->target, *w_->types.builtin_of(value.type)) && ast::is_negative(value.bits);
      return negative ? "-" + ast::wide::decimal(ast::wide::neg(value.bits)) : ast::wide::decimal(value.bits);
    }
    if (how == 'c') {
      std::string t = w_->values.narrow_string(ConstId(u32(raw))).value_or("");
      if (!t.empty() && t.back() == '\0') t.pop_back();  // the terminating null
      return t;
    }
    return w_->types.spell(ast::QualType(u32(raw)));
  }

private:
  static void attach_constant_body(interp::Callee& callee, const irgen::FunctionIr& ir);
  struct ClassAlignment {
    u8 value = 0;  // the selected written alignment, zero for a zero-only sequence
    u32 at = 0;    // in the item, for diagnostics
    u64 natural = 0;  // once the definition's natural alignment has been computed
    std::vector<std::pair<u32, u32>> specifiers;  // the applied ranges in the region
    std::vector<u32> zeros;  // zero operands that GCC diagnoses, relative to the item
    bool dependent = false;  // a member's alignment is checked again when its class is instantiated
    bool gnu = false;  // GNU `aligned` after the definition: it raises the alignment, never lowers it
    u64 effective(u64 natural_alignment) const { return value ? value : natural_alignment; }
  };
  std::map<u32, ClassAlignment> class_alignments_;
  // By class template or partial specialization definition item: its class-head alignment, whose
  // operands each specialization evaluates again (`instantiate_class_alignment`, [dcl.align]).
  std::map<u32, ClassAlignment> class_template_alignments_;
  std::optional<u8> instantiate_class_alignment(EntityId spec, u32 item, u32 point, sema::ClassRec& record,
                                                std::span<const ast::TemplateParamSema> params, const sema::Bindings& args);
  std::map<u32, std::vector<std::pair<u32, u32>>> field_alignment_specifiers_;
  // A member-declaration item's unnamed bit-fields ([class.bit]/2), which declare nothing: each
  // with `before` the ordinal of the declaration after it in the item's `decls`.
  std::map<u32, std::vector<sema::UnnamedBitFieldRec>> unnamed_bit_fields_;
  void validate_class_alignment(u32 item, EntityId cls, sema::ClassRec& record, std::vector<engine::Diagnostic>& diags);
  bool has_unapplied_class_layout(u32 item, const ClassContent& content) const;
  bool in_attributed_namespace(u32 item) const;
  std::optional<EntityId> peer_root_destructor_key(EntityId cls) const;
  std::optional<DerivedVirtualDestructor> derived_virtual_destructor_layout(EntityId cls) const;
  bool class_layout_uncertain(EntityId cls, const sema::ClassRec& record, u32 point) const;
  std::optional<QualType> copy_move_constructor_parameter(const sema::MemberDeclRec& member, QualType owner) const;
  std::optional<QualType> assignment_parameter(const sema::MemberDeclRec& member, QualType owner) const;
  // The [class.prop] facts of a completed class's special members (special_member_facts.cpp):
  // `trivial_copyability`, `gcc_copyability` and `move_template_nontrivial` of its record.
  void record_trivial_copyability(u32 item, EntityId cls, sema::ClassRec& rec, std::optional<u32> point);
  // The class `owner` whose facts are computed, recorded as `rec` and defined by `item`. With its
  // `draft` facts, these are GCC's: its implicitly declared members select no constructor or
  // assignment template of a subobject's class, and its written ones keep the draft's (#2079).
  struct SubobjectContext {
    u32 item;
    std::optional<u32> point;
    EntityId owner;
    const sema::ClassRec& rec;
    const sema::TrivialCopyability* draft;
  };
  sema::TrivialCopyability class_trivial_copyability(const SubobjectContext& at);
  // What the implicit or defaulted special members of `at.owner` select for its subobject of type
  // `type`, by the facts of the subobject's class (special_member_facts.cpp).
  sema::TrivialCopyability subobject_operations(const SubobjectContext& at, QualType type, bool base, bool mutable_);
  sema::CopyOperation resolved_subobject_operation(const SubobjectContext& at, QualType t, bool base, bool mutable_,
                                                   SpecialMember kind, sema::CopyOperation fallback);

  enum class State : u8 { empty, running, done };
  template <class V>
  struct Cell {
    State state = State::empty;
    Result<V> result;
  };

  const bool exceptions_enabled_;
  const bool rtti_enabled_;
  const bool threadsafe_statics_;
  const ast::Compatibility compatibility_;
  sema::World* w_;
  const pp::Region* r_;
  ItemsView view_;
  const ItemsView* items_;
  std::set<NameProbe>* probes_ = nullptr;
  NameProbe last_probe_{Probe::declares, {}, "\n"};
  bool may_have_virtual_layouts_ = true;
  std::map<u32, u32> declared_scan_;  // by entity: the items `ensure_declared` has gone through
  std::shared_ptr<const Index> ix_;
  std::span<const SourceImport> source_imports_;
  const std::vector<ItemId>& ids_ = ix_->ids;
  const std::unordered_map<u32, u32>& index_ = ix_->index;
  // An item's cells, made as the analysis reaches it: a group's Program reaches few (#947).
  template <class V>
  class Cells {
   public:
    const std::optional<Result<V>>& operator[](u32 k) const {
      auto it = cells_.find(k);
      return it == cells_.end() ? none_ : it->second;
    }
    std::optional<Result<V>>& at(u32 k) { return cells_[k]; }
    void add_items(std::set<u32>& out) const {
      for (const auto& [k, cell] : cells_)
        if (cell) out.insert(k);
    }
   private:
    std::map<u32, std::optional<Result<V>>> cells_;
    static inline const std::optional<Result<V>> none_{};
  };
  Cells<ast::ItemSema> item_cells_;
  Cells<ast::BodySema> body_cells_;
  Cells<ast::ClassDef> class_cells_;
  std::map<u32, u32> class_items_;     // by class entity: its defining item
  std::map<u32, EntityId> class_entities_;  // by class item: the class it defines
  // By member function or static data member entity: its declaration in this unit's class, an
  // item of this unit (#156).
  std::map<u32, DeclId> member_decls_;
  sema::Classes classes_{w_->ins, w_->types};  // this unit's class and enumeration records (#115)
  struct Classified {
    sema::CopyState state;
    bool calls = false;  // a trivial subobject operation is a call (`MemberDeclRec::trivial_call`)
    // For a move constructor: no subobject's construction is potentially-throwing ([except.spec]/8).
    bool nonthrowing = true;
  };
  Classified classify_special_member(u32 item, EntityId cls, const sema::ClassRec& rec, EntityId function,
                                     SpecialMember kind, bool const_source, std::optional<u32> point);
  bool copy_takes_const(const sema::ClassRec& rec, bool assignment) const;
  // A volatile class object or an array of them: no implicit copy or move operation takes one.
  bool volatile_class(QualType t) const {
    auto& types = w_->types;
    for (t = types.canonical(t); types.is_array(t);)
      t = types.canonical(types.add_cv(types.rec(t).inner, sema::Types::cv(t)));
    return types.is_class(t) && sema::Types::is_volatile(t);
  }
  bool calls_trivial_member(const sema::ClassRec& rec, const ast::DeclSema& decl, bool calls) const;
  void defaulted_constructors(u32 item, EntityId cls, sema::ClassRec& rec, bool implicit_copy, std::optional<u32> point);
  // An enumerator initializer can synchronously instantiate another enum definition.
  struct DefiningEnum {
    const DefiningEnum*& active;
    EntityId entity;
    const sema::EnumRec& record;
    const DefiningEnum* previous;

    DefiningEnum(const DefiningEnum*& active, EntityId entity, const sema::EnumRec& record)
        : active(active), entity(entity), record(record), previous(std::exchange(active, this)) {}
    DefiningEnum(const DefiningEnum&) = delete;
    ~DefiningEnum() { active = previous; }
  };
  const DefiningEnum* defining_enum_ = nullptr;
  // What each namespace-scope using-declaration introduces, by (item, name ordinal): the
  // declarations qualified lookup found at it ([namespace.udecl]/1).
  std::map<std::pair<u32, u32>, std::vector<DeclId>> using_targets_;
  // By (member item, class entity): the base member functions a member using-declaration names
  // ([namespace.udecl]), as lookup in its nominated base found them; for a specialization, as
  // its instantiation of the item found them. `introduce_members` filters them.
  std::map<std::pair<u32, u32>, std::vector<sema::MemberDeclRec>> member_usings_;
  // By (member item, class entity): the direct bases whose constructors a member
  // using-declaration inherits ([namespace.udecl]/3). `introduce_members` records them on the class.
  std::map<std::pair<u32, u32>, std::vector<EntityId>> member_inheriting_ctors_;
  // By (member item, class entity): the base data members, static data members and enumerators
  // a member using-declaration names (#1425), with the nominated base and the declaration lookup
  // found there (`Found::access_entity`). `introduce_members` makes them members of the class.
  struct UsingValue {
    NameId name{};
    EntityId base = EntityId::none;
    EntityId declaration = EntityId::none;  // `Found::entity`, which a repeat names again (/8)
    EntityId accessed = EntityId::none;     // `Found::access_entity`
  };
  std::map<std::pair<u32, u32>, std::vector<UsingValue>> member_using_values_;
  // The enumeration each member using-enum-declaration names, by (item, class) ([enum.udecl]).
  std::map<std::pair<u32, u32>, EntityId> member_using_enums_;
  // By class template (or partial specialization) entity: the names its using-declarations take
  // from a dependent base, which its definition looks up in each specialization.
  std::map<u32, std::set<NameId>> dependent_member_usings_;
  struct DependentUsingKey {
    QualType qualifier;
    NameId name;
    std::optional<QualType> conversion;
    bool operator==(const DependentUsingKey&) const = default;
  };
  // By (member item, class entity): written dependent member using-declarators for duplicate checks.
  std::map<std::pair<u32, u32>, std::vector<DependentUsingKey>> dependent_member_using_keys_;
  struct AsmLabel {
    u32 item = 0, offset = 0;
    std::string spelling;
  };
  std::map<u32, AsmLabel> asm_labels_;  // the last written label per entity
  std::map<u32, SymbolAttrs> symbol_attrs_;  // sparse GNU/Clang symbol attributes (used, constructor, export/import)
  std::map<u32, ast::DeclSema> class_heads_;  // by class item: the class's record, for its members
  std::map<u32, lex::Tk> class_definition_keys_;  // by defining item: the parsed class-key
  std::map<u32, u32> class_templates_;        // by class template entity: its defining item
  std::map<std::pair<u32, u32>, Result<ast::ItemSema>> class_member_cells_;  // by (member item, specialization)
  std::set<u32> classes_instantiating_;
  std::set<u32> classes_instantiated_;  // by specialization: instantiated in this unit
  std::set<EntityId> failed_member_class_instantiations_;  // diagnosed while replaying the definition
  // A class can be blocked by its own assertion or one in a required class.
  std::set<EntityId> failed_class_assertions_;
  std::set<u32> items_with_failed_assertion_dependencies_;
  std::vector<std::pair<u32, u32>> class_member_order_;  // the cells above, in order of analysis
  struct ScopedEnumDefinition {
    u32 item;
    enum class State : u8 { pending, running, complete, failed } state = State::pending;
  };
  std::map<EntityId, ScopedEnumDefinition> scoped_enum_definitions_;
  u32 scoped_enum_depth_ = 0;
  std::map<u32, Dmi> dmis_;                       // by field entity
  std::set<EntityId> replaying_default_members_;
  std::set<std::tuple<EntityId, ItemId, u32>> replaying_function_defaults_;
  std::map<u32, std::vector<sema::BaseRec>> class_bases_;  // by class entity
  std::map<u32, std::vector<ClassBasePattern>> class_base_patterns_;  // by defining item, in declaration order
  struct AliasCallPattern { u32 item, begin, end; sema::AliasCallPattern call; };
  std::map<EntityId, AliasCallPattern> alias_call_patterns_;
  std::set<std::pair<u32, u32>> dependent_type_trait_operands_;  // source item and token offset
  std::set<EntityId> failed_type_trait_instantiations_;
  std::map<u32, u32> nested_constraint_operand_ends_;  // offsets in this program's token region
  const std::vector<std::string>& ns_of_ = ix_->ns_of;
  const std::vector<std::string>& eff_ns_ = ix_->eff_ns;
  const std::vector<ast::GnuVisibility>& namespace_visibility_ = ix_->namespace_visibility;  // by lexical occurrence
  const std::string& name_ns(u32 item, u32 name) const { return name_ns(*ix_, item, name); }
  const std::string& name_eff_ns(u32 item, u32 name) const { return name_eff_ns(*ix_, item, name); }
  const std::vector<std::string>& inner_of_ = ix_->inner_of;
  const std::vector<bool>& in_class_ = ix_->in_class;
  const std::unordered_map<std::string_view, std::vector<std::pair<u32, u32>>>& by_name_ = ix_->by_name;
  std::map<std::string, EntityId> ns_entities_;
  std::map<u32, std::string> ns_paths_;           // by namespace entity
  std::optional<std::map<std::string, std::vector<InlineNamespace>>> imported_inline_namespaces_;
  std::map<std::string, u32> imported_namespace_definitions_;
  struct ClangNamespace {
    u32 ordinary = items::none;
    u32 inlined = items::none;
    void introduce(bool is_inline, u32 item) {
      u32& first = is_inline ? inlined : ordinary;
      first = std::min(first, item);
    }
  };
  std::map<std::string, ClangNamespace> clang_namespaces_;
  std::map<std::pair<u32, std::string>, bool> clang_local_namespaces_;
  std::map<EntityId, std::vector<std::string>> namespace_lookup_profiles_;
  // The target namespace of a qualified C-linkage function, by (item, declarator ordinal).
  std::map<std::pair<u32, u32>, std::string> qualified_c_functions_;
  std::vector<Directive> directives_ = ix_->directives;  // this Program resolves their targets

  // A deque: analysing a synthesized body can instantiate a class, which synthesizes more members
  // while the body's record is referred to.
  std::deque<Synthesized> synth_;
  std::map<std::size_t, ast::BodySema> synth_bodies_;
  // A copy or move assignment operator, implicit or defaulted on its first declaration.
  struct PendingCopyAssignment {
    Synthesized definition;
    sema::CopyAssignment state;
    std::optional<ast::BodySema> body = std::nullopt;
    std::vector<sema::Demand> demands{};
    bool calls = false;  // trivial, but its definition calls a subobject's operator
    bool checking = false;
    bool emitted = false;
  };
  std::map<EntityId, PendingCopyAssignment> copy_assignments_;
  // A constructor defaulted on its first declaration that is neither trivial nor deleted. It is
  // implicitly defined where something uses it ([dcl.fct.def.default]). `definition.item` is its
  // declaration's item.
  struct DefaultedConstructor {
    Synthesized definition;
    std::optional<Result<ast::BodySema>> body = std::nullopt;
    bool emitted = false;
  };
  std::map<EntityId, DefaultedConstructor> defaulted_constructors_;
  std::map<EntityId, Synthesized> defaulted_destructors_;  // nontrivial ones nothing uses yet
  std::map<EntityId, std::optional<bool>> defaulted_nonthrowing_;  // by special member; none while it is decided
  const Result<ast::BodySema>& defaulted_constructor_body(DefaultedConstructor& constructor);
  std::unique_ptr<sema::Questions> synthesis_questions(EntityId cls, u32 item);
  struct PendingMoveConstructor {
    Synthesized definition;
    ast::BodySema body;
    std::vector<sema::Demand> demands;
  };
  std::map<EntityId, PendingMoveConstructor> move_constructors_;
  std::deque<Instance> instances_;               // a deque: instances are referred to as they are added
  std::vector<const Instance*> instance_order_;  // the completed ones, in order of instantiation
  std::map<EntityId, std::vector<engine::DiagnosticNote>> instantiation_sites_;
  std::set<Fp128> direct_instantiation_sites_;  // Specializations whose notes start at their own written demand.
  std::set<EntityId> type_only_instances_;  // specializations instantiated for type checking
  std::set<EntityId> pattern_probe_instances_;  // checked for immediate status in an uninstantiated body
  std::map<u32, std::size_t> instance_index_;    // by specialization: its slot in `instances_`
  std::set<u32> instantiating_;                  // specializations whose instantiation is running
  std::map<u32, u32> var_templates_;             // by variable template entity: its defining item
  std::map<u32, u32> explicit_specs_;            // by specialization: the item of its first explicit specialization
  // By function: the item of its first explicit instantiation declaration, and definition.
  std::map<u32, u32> instantiation_declarations_, instantiation_definitions_;
  std::map<u32, u32> class_points_;              // by class template specialization: its point of instantiation
  u32 spec_scan_ = 0;  // how many of the index's specializations `specializations_before` has analysed
  // How many of `Index::specializations_by_name`'s, by name, and of its unnamed ones, the
  // by-entity `specializations_before` has analysed.
  std::unordered_map<std::string_view, std::size_t> named_spec_scan_;
  std::size_t unnamed_spec_scan_ = 0;
  std::map<u32, std::vector<Partial>> partials_;  // by template entity, in order of declaration
  std::map<u32, PartialReplay> partial_replays_; // by item with deferred checks in its template arguments
  std::set<u32> partial_matching_;              // specializations whose arguments are being substituted
  std::set<u32> global_resolving_;              // undefined specializations whose declared type is being substituted
  std::map<u32, u32> ambiguous_;                 // specializations whose choice was diagnosed: first point
  engine::Loc end_at_{};                         // the END worklist's demand being instantiated
public:
  // Where in its item an explicit specialization names its specialization, for diagnostics.
  void specialization_named_at(EntityId e, u32 offset) { spec_names_.emplace(std::to_underlying(e), offset); }
private:
  std::map<u32, u32> spec_names_;
  std::map<u32, u32> class_patterns_;            // by class specialization: the item it was instantiated from
  std::map<u32, sema::Bindings> class_args_;     // by class specialization: its pattern's arguments
  std::deque<VarInstance> var_instances_;        // a deque: their records are referred to as they are added
  std::map<u32, std::size_t> var_index_;         // by specialization: its slot in `var_instances_`
  std::set<u32> var_instantiating_;

  bool depth_reported_ = false;
  bool depth_reported_at_end_ = false;
  u32 members_running_ = 0;  // static data member initializers being instantiated, nested
  std::vector<engine::Diagnostic> end_diags_;    // the END phase's own
  std::vector<EntityId> required_;
  std::vector<EntityId> implicit_allocation_functions_;  // in order of first use
  std::vector<EntityId> library_functions_;              // in order of first use
  std::vector<EntityId> template_parameter_objects_;     // in order of first use
  std::vector<EntityId> type_info_uses_;                 // in order of first use
  std::optional<QualType> type_info_class_;              // std::type_info, once `typeid` names it
  bool has_typed_dynamic_cast_ = false;
  std::map<u32, std::optional<irgen::FunctionIr>> instance_irs_;  // instantiated and implicit bodies, by entity
  std::map<u32, std::optional<irgen::FunctionIr>> closure_irs_;  // by closure member

public:
  // The class a class item defines, none if its head failed. The class's own declarators ask it
  // while its item is analysed, so it is read from what the item declared before them.
  EntityId class_entity(u32 item) {
    if (!class_entities_.contains(item)) item_sema(item);
    auto it = class_entities_.find(item);
    return it == class_entities_.end() ? EntityId::none : it->second;
  }

private:
  // [dcl.enum]: a scoped enumerator belongs only to the enumeration's scope.
  bool scoped_enumerator(const ast::DeclSema& declaration) const {
    if (declaration.kind != ast::DeclKind::enumerator || declaration.entity == EntityId::none) return false;
    const auto* enumeration = classes_.find_enum(w_->entities.rec(declaration.entity).scope);
    return enumeration && enumeration->scoped;
  }

  static constexpr u32 class_def_key(u32 item) { return item | 0x80000000u; }
  std::vector<u32> running_;
  std::set<u32> static_template_id_items_;  // class template members whose written type is a template-id
  // Whether the analysis of item `k` is running (an item that asks about one asks too early).
  bool running(u32 k) const { return std::ranges::find(running_, k) != running_.end(); }
  std::set<u32> ordinary_friend_items_;  // the source item of each supported unqualified friend
  std::set<u32> templated_friend_items_;  // the item of each friend function a class template defines
  std::map<u32, bool> befriended_template_items_;  // declaration-only friend template items, with whether qualified
  std::set<EntityId> unapplied_declaration_attributes_;
  bool friend_body_ready(u32 definition) const {
    if (!ordinary_friend_items_.contains(definition)) return true;
    const u32 parent = items_->items[definition].parent;
    if (classes_.is_defined(class_entities_.at(parent))) return true;
    // Earlier friends can be found inside the member list. A deduction or constant evaluation
    // there cannot ask for the body while that body's complete class is still being assembled.
    return std::ranges::none_of(running_, [&](u32 key) {
      if (key == class_def_key(parent)) return true;
      return key < items_->items.size() && (key == parent || items_->items[key].parent == parent);
    });
  }
  bool enclosing_class_in_progress(u32 p) const {
    const u32 last = last_member(p);
    return std::ranges::any_of(running_, [&](u32 key) {
      return key == class_def_key(p) || (key < items_->items.size() && key >= p && key <= last);
    });
  }
  // Whether the body at `definition` can be analysed: a member's body is a complete-class context
  // of every enclosing class ([class.mem.general]/8), so not while any enclosing class's members
  // are still being declared.
  bool member_body_ready(u32 definition) const {
    // A defaulted comparison has no written body: it is implicitly defined once its own class is
    // complete ([class.compare.default]), so the enclosing classes need not be.
    if (defaulted_comparison_body(definition)) {
      const u32 parent = items_->items[definition].parent;
      if (parent == items::none || items_->items[parent].kind != ItemKind::class_def) return true;
      const auto cls = class_entities_.find(parent);
      return (cls != class_entities_.end() && classes_.is_defined(cls->second)) ||
             !std::ranges::contains(running_, class_def_key(parent));
    }
    for (u32 p = items_->items[definition].parent;
         p != items::none && items_->items[p].kind == ItemKind::class_def;
         p = items_->items[p].parent) {
      const auto cls = class_entities_.find(p);
      if (enclosing_class_in_progress(p) &&
          !(cls != class_entities_.end() && classes_.is_defined(cls->second)))
        return false;
    }
    return true;
  }
  EntityId enclosing_unpublished_class(u32 item) const {
    EntityId outermost = EntityId::none;
    for (u32 p = items_->items[item].parent;
         p != items::none && items_->items[p].kind == ItemKind::class_def;
         p = items_->items[p].parent) {
      if (!enclosing_class_in_progress(p)) continue;
      const auto e = class_entities_.find(p);
      if (e != class_entities_.end() && e->second != EntityId::none && !classes_.is_defined(e->second))
        outermost = e->second;
    }
    return outermost;
  }
  struct DestructorDeclaration {
    u32 at;
    std::optional<bool> nonthrowing;  // a written exception specification, if present
    bool defaulted;
    std::optional<bool> implicit_nonthrowing{};  // the specification inferred from the class's subobjects
  };
  std::map<EntityId, DestructorDeclaration> destructor_declarations_;
  std::map<EntityId, std::vector<std::optional<std::pair<u32, u32>>>> member_default_tokens_;
  std::map<EntityId, std::vector<std::optional<u32>>> member_default_starts_;
  std::map<EntityId, EntityId> overridden_virtuals_;  // by overriding member's entity
  struct DeferredNestedClass {
    u32 item = items::none;
    EntityId cls = EntityId::none;
    bool member_declarations_valid = true;
    bool implicit_move = false;
  };
  std::map<EntityId, std::vector<DeferredNestedClass>> deferred_nested_classes_;
  enum class ReplayState { pending, active, finished };
  struct PendingMemberDefault {
    EntityId cls = EntityId::none;
    NodeId* slot = nullptr;  // the published default remains a replay handle until completion finishes
    std::size_t parameter = 0;
    std::pair<u32, u32> tokens{};
    ReplayState state = ReplayState::pending;
    NodeId result = NodeId::none;
  };
  struct ClassCompletionTarget {
    EntityId cls = EntityId::none;
    sema::ClassRec* record = nullptr;
    Result<ast::ClassDef>* out = nullptr;
    ReplayState destructor = ReplayState::pending;
  };
  // During completion of a class (and any nested classes deferred to it), a member default can
  // need an exception specification, and a specification can need an omitted default.
  struct ClassCompletion {
    EntityId cls = EntityId::none;
    sema::ClassRec& record;
    Result<ast::ClassDef>& out;
    ClassCompletion* outer = nullptr;
    std::map<EntityId, ClassCompletionTarget> targets{};
    std::map<std::pair<EntityId, u32>, PendingMemberDefault> defaults{};
    std::set<EntityId> active_exceptions{};
    ClassCompletionTarget* target(EntityId c) {
      auto it = targets.find(c);
      return it == targets.end() ? nullptr : &it->second;
    }
  };
  ClassCompletion* class_completion_ = nullptr;
  ClassCompletion* class_completion(EntityId cls) const;
  void bind_destructor_and_defaults(EntityId cls, sema::ClassRec& rec, Result<ast::ClassDef>& out,
                                    std::span<const DeferredNestedClass> deferred = {});
  std::optional<bool> resolve_destructor_exception(ClassCompletion& completion, EntityId cls, sema::Sema* caller, u32 at);
  // A class completed while a subobject's destructor specification was still deferred to an
  // enclosing class ([class.mem.general]) has an unknown implicit specification until then.
  std::set<EntityId> pending_implicit_destructors_;
  // A class whose virtual destructor check waits for such a specification ([except.spec]/8).
  struct PendingVirtualCheck {
    u32 item = items::none;            // where the check reports
    bool deferred_exception = false;   // the class's own written specification was deferred
  };
  std::map<EntityId, PendingVirtualCheck> pending_virtual_destructor_checks_;
  std::optional<bool> subobject_destructor_noexcept(const sema::ClassRec& rec, ClassCompletion* completion,
                                                    sema::Sema* caller, u32 at);
  std::optional<bool> recompute_implicit_destructor(EntityId cls, ClassCompletion* completion, sema::Sema* caller, u32 at);
  void set_implicit_destructor_noexcept(sema::ClassRec& rec, bool nonthrowing);
  bool destructor_noexcept_deferred(EntityId cls, const sema::ClassRec& rec) const;
  // Returns false when the check must wait for a deferred specification.
  bool check_virtual_destructor(u32 item, EntityId cls, const sema::ClassRec& rec, bool deferred_exception,
                                std::vector<engine::Diagnostic>& diags, bool allow_wait);
  NodeId resolve_member_default(ClassCompletion& completion, EntityId function, PendingMemberDefault& pending,
                                sema::Sema* caller, u32 at);
  void bind_member_defaults(EntityId cls, sema::ClassRec& rec, Result<ast::ClassDef>& out,
                            ClassCompletion* completion = nullptr);
  NodeId bind_member_default(EntityId cls, EntityId function, std::size_t parameter, std::pair<u32, u32> tokens,
                            Result<ast::ClassDef>& out);
  // A class template specialization's member defaults, each kept as its written tokens until a
  // call uses it ([temp.inst]/12); `AtItem::replay_member_default` instantiates it.
  void pend_member_defaults(sema::ClassRec& rec);
  std::map<EntityId, std::pair<u32, u32>> special_member_exception_tokens_;
  std::map<EntityId, std::optional<QualType>> special_member_exception_types_;
  // [class.compare.default]: what its complete class decides of a defaulted comparison operator
  // function: whether it is deleted ([class.compare.default], [class.eq]), and its type with
  // the implicit exception specification when none is written ([except.spec]).
  struct DefaultedComparison {
    bool deleted;
    QualType type;
    DeclId decl;
    // A class template specialization's own declaration; `decl` names its pattern's item.
    std::optional<ast::DeclSema> instance = std::nullopt;
  };
  std::map<EntityId, DefaultedComparison> defaulted_comparisons_;
  void complete_defaulted_comparisons(EntityId cls, sema::ClassRec& rec, std::optional<u32> point = std::nullopt);
  void declare_implicit_equalities(
      sema::ClassRec& rec, std::span<const std::pair<DeclId, ast::DeclSema>> spaceships,
      std::function_ref<void(EntityId, DeclId, sema::MemberDeclRec*, std::optional<ast::DeclSema>)> complete);
  // [class.compare.default]/5: an implicitly declared `operator==`, defined where something uses
  // it. `definition.item` is its `<=>`'s item; no body when it is deleted.
  struct ImplicitEquality {
    Synthesized definition;
    std::optional<ast::BodySema> body;
    std::vector<sema::Demand> demands;
    bool emitted = false;
  };
  std::map<EntityId, ImplicitEquality> implicit_equalities_;
  bool comparison_subobjects(sema::Sema& sm, EntityId cls, Ex x, Ex y, std::function_ref<bool(Ex, Ex)> each);
  std::optional<Ex> defaulted_equality(sema::Sema& sm, EntityId cls, Ex x, Ex y);
  // [class.spaceship]: a defaulted three-way comparison's return type R and its subobject
  // comparisons, each `xi <=> yi` as the synthesized three-way comparison of type R, then
  // `static_cast<R>(std::strong_ordering::equal)` for when every one is equal.
  struct ThreeWaySubobject {
    Ex initializer, variable, unequal, return_value;
    u32 local;
  };
  struct DefaultedThreeWay {
    QualType result;
    std::vector<ThreeWaySubobject> subobjects;
    Ex equal;
  };
  std::optional<DefaultedThreeWay> defaulted_three_way(sema::Sema& sm, EntityId cls, Ex x, Ex y, QualType declared);
  // The class and the two operands `x` and `y` of defaulted comparison `f`, whose parameters are
  // the locals `params` (a member's object parameter is `*this`).
  struct ComparisonOperands {
    EntityId cls;
    Ex x, y;
  };
  std::optional<ComparisonOperands> comparison_operands(sema::Sema& sm, const ast::DeclSema& f, std::span<const u32> params);
  void bind_special_member_exception(EntityId cls, sema::ClassRec& rec, Result<ast::ClassDef>& out, EntityId entity);
  struct MemberException {
    u32 item;
    std::optional<std::pair<u32, u32>> condition_tokens;
  };
  struct MemberExceptionPattern {
    std::vector<u32> calls;
    std::vector<sema::Expansion> expansions;
    bool dependent_type_traits = false;
    std::optional<bool> nonthrowing = std::nullopt;
  };
  std::map<EntityId, MemberException> member_exceptions_;
  // Read a function template's trailing return type again if substitution leaves it dependent
  // (#1884), or if a lambda body must be checked outside the immediate context (#2349).
  struct TrailingReturn {
    u32 item;
    std::pair<u32, u32> tokens;
    bool has_lambda;
  };
  std::map<EntityId, TrailingReturn> trailing_returns_;
  struct LambdaValueDefault {
    u32 item;
    std::pair<u32, u32> tokens;
  };
  // A lambda body in a dependent default must be checked when that default is used.
  std::map<std::pair<EntityId, sema::u16>, LambdaValueDefault> lambda_value_defaults_;
  std::set<std::tuple<EntityId, sema::u16, u32>> replaying_lambda_value_defaults_;
  void publish_lambda_body_diagnostics(std::span<const engine::Diagnostic> diagnostics,
                                      std::span<const engine::Diagnostic> lambda_body_diagnostics) {
    for (const auto& diagnostic : lambda_body_diagnostics)
      if (std::ranges::contains(diagnostics, diagnostic) && !std::ranges::contains(end_diags_, diagnostic))
        end_diags_.push_back(diagnostic);
  }
  std::map<std::pair<EntityId, u32>, std::optional<QualType>> resolved_trailing_returns_;
  std::set<std::pair<EntityId, u32>> replaying_trailing_returns_;
  std::map<EntityId, std::vector<u32>> trailing_return_calls_;  // the pattern's dependent calls
  std::map<u32, std::optional<MemberExceptionPattern>> member_exception_patterns_;
  std::set<EntityId> replaying_member_exceptions_;
  std::map<EntityId, QualType> resolved_member_exceptions_;
  void check_member_exception_patterns(EntityId cls, const sema::ClassRec& rec, Result<ast::ClassDef>& out);
  void check_function_exception_pattern(EntityId entity, std::vector<ast::TemplateParamSema> head,
                                        std::span<const ast::ParamSema> params, u32 item, sema::Sema& caller);
  void check_default_member_initializers(const sema::ClassRec& rec, Result<ast::ClassDef>& out);
  void prepare_move_constructor(u32 item, EntityId cls, sema::ClassRec& rec);
  void declare_move_constructor(u32 item, EntityId cls, sema::ClassRec& rec, std::optional<u32> point);
  std::map<u32, std::vector<std::vector<ast::TemplateParamSema>>> outer_heads_;  // by item
  // By the item of `template<…> class O<…>::I { … }`: its template-head, whose scope its members
  // are in ([temp.mem.class]).
  std::map<u32, std::vector<ast::TemplateParamSema>> member_class_heads_;
  std::map<std::pair<u32, u32>, StaticInitializer> static_initializers_;  // by (member item, ordinal)
  std::map<std::pair<EntityId, MemberDemand>, bool> member_layout_demands_;
  std::map<u32, LazyMember> lazy_members_;                 // by member entity
  std::vector<EntityId> used_members_;                     // in order of first use
  std::set<u32> value_dependent_members_;
  std::map<u32, ConstId> member_inits_;  // by lazily initialized member
  std::map<u32, std::pair<u32, ConstId>> constants_;                // by entity: (item, value)
  std::map<u32, std::vector<std::pair<u32, ast::DeclSema>>> decls_;  // by entity: (item, record)
  std::map<EntityId, u32> constinit_declarations_;  // earliest declaration requiring static initialization
  std::map<u32, u32> definitions_;               // by function entity: its defining item
  std::map<u32, std::optional<irgen::FunctionIr>> irs_;  // by item: function_ir, none if it failed
  std::pmr::unsynchronized_pool_resource arena_;  // the frames' arena (§9.3)

  friend class ItemAnalysis;
  friend class AtItem;
  friend class AtomAnalysis;
  friend class BodyAnalysis;
  friend class AtInstantiation;
};

std::set<EntityId> Program::uncertain_object_layouts(bool include_lifecycle_signatures) const {
  const auto& region = this->region();
  const auto& items = this->items().items;
  std::set<EntityId> uncertain;
  std::set<EntityId> annotated_tags;
  std::set<std::uint32_t> uncertain_definitions;
  // Sema erases alias types. Remember affected spellings across alias declarations so a
  // scalar alias that changed layout also makes records using it uncertain.
  std::set<std::string_view> aliases;
  auto uncertain_alias = [&](const items::Item& item, u32 end) {
    if (aliases.empty()) return false;
    for (std::uint32_t i = item.begin; i < end; ++i) {
      auto tok = region.tokens[i];
      if (tok.kind == lex::Tk::identifier && aliases.contains(region.name(tok)) &&
          !std::ranges::contains(item.names, i - item.begin, &items::DeclName::offset)) return true;
    }
    return false;
  };
  for (std::uint32_t k = 0; k < items.size(); ++k) {
    const auto* analysed = analysed_item(k);
    if (!analysed) continue;  // before reading the item: a group reads only what it analysed (#947)
    const auto& item = items[k];
    const bool definition = item.kind == items::ItemKind::class_def;
    const bool enum_definition = item.kind == items::ItemKind::enum_def;
    if (!analysed || (!definition && !enum_definition && item.kind != items::ItemKind::declaration)) continue;
    bool packed = definition && layout_may_be_packed(region, item.begin, item.brace_end);
    // The attributes immediately after the type's closing brace can still apply to
    // the type. Those within a following declarator apply to the declared name.
    // An alias can also carry such an attribute, into a declaration or an enum-base.
    const bool alias_annotated = !definition && uncertain_alias(item, enum_definition ? item.brace_begin : item.end);
    bool type_annotated = alias_annotated || record_layout_attribute(region, item, applied_alignment_specifiers(k));
    const bool trailing = (definition || enum_definition) && layout_attribute(region, item.brace_end, item.end);
    bool annotated = type_annotated || trailing;
    if (!packed && !annotated) continue;
    const auto declarations = w_->ins.seqs.elements(analysed->decls);
    if (type_annotated && !alias_annotated && std::ranges::any_of(declarations, [&](const ast::DeclSema& declaration) {
          return member_has_overlap(w_->ins, declaration);
        })) {
      type_annotated = record_layout_attribute(region, item, applied_alignment_specifiers(k), /*applied_overlap=*/true);
      annotated = type_annotated || trailing;
      if (!packed && !annotated) continue;
    }
    if (definition && (packed || type_annotated)) uncertain_definitions.insert(k);
    for (const auto& d : declarations) {
      if (d.entity == EntityId::none) continue;
      if (d.kind == ast::DeclKind::class_ && (packed || type_annotated)) {
        uncertain.insert(d.entity);
        if (!definition) annotated_tags.insert(d.entity);
      }
      if (type_annotated && d.kind == ast::DeclKind::enum_) uncertain.insert(d.entity);
      if (include_lifecycle_signatures && type_annotated && d.kind == ast::DeclKind::function &&
          (d.flags & (sema::decl_flag::constructor | sema::decl_flag::destructor))) uncertain.insert(d.entity);
      if (annotated && d.kind == ast::DeclKind::data_member) {
        uncertain.insert(w_->entities.rec(d.entity).scope);
        if (item.parent != items::none) uncertain_definitions.insert(item.parent);
      }
      if (annotated && d.kind == ast::DeclKind::type_alias) {
        if (w_->types.is_class(d.type)) uncertain.insert(w_->types.class_of(d.type));
        else aliases.insert(w_->ins.names.spelling(w_->entities.rec(d.entity).name));
      }
    }
  }
  // Instantiated classes have their own entities. Their packing and field declarations
  // come from the selected pattern, which may be a partial specialization.
  for (EntityId c : classes().classes()) {
    auto pattern = class_pattern_item(c);
    if (pattern && (uncertain_definitions.contains(*pattern) || annotated_tags.contains(w_->entities.rec(c).templ)))
      uncertain.insert(c);
  }
  return uncertain;
}

// Sema's questions, asked at an item's prefix (§B1.4).
class AtItem final : public sema::Questions {
public:
  AtItem(Program& p, u32 item, bool self) : from(p.ns_of(item)), p_(&p), item_(item), self_(self) {}
  bool exceptions_enabled() const override { return p_->exceptions_enabled(); }
  bool rtti_enabled() const override { return p_->rtti_enabled(); }
  ast::Compatibility compatibility() const override { return p_->compatibility(); }
  const sema::Classes& classes() override { return p_->classes(); }
  sema::CopyAssignment require_copy_assignment(EntityId f) override { return p_->require_copy_assignment(f); }
  std::optional<bool> defaulted_nonthrowing(EntityId f) override { return p_->defaulted_nonthrowing(f); }
  const sema::ClassRec& publish_class(EntityId c, sema::ClassRec r, sema::Sema& context) override {
    return p_->publish_class(c, std::move(r), item_, context);
  }
  EntityId enclosing_namespace() override { return p_->namespace_entity(p_->ns_of(item_)); }
  const sema::EnumRec* defining_enum(EntityId e) override { return p_->defining_enum(e); }
  bool require_enum_definition(EntityId e) override {
    const bool ready = p_->require_enum_definition(e, point());
    observed_enum_definition_failure |= !ready;
    return ready;
  }
  std::set<EntityId> uncertain_object_layouts() override { return p_->uncertain_object_layouts(); }
  bool peer_pure_dispatch(EntityId cls) override { return p_->peer_pure_dispatch(cls); }
  void use_typed_dynamic_cast() override { p_->has_typed_dynamic_cast_ = true; }
  u32 presumed_line(engine::Loc at) override { return p_->presumed_line(at); }
  sema::PresumedSource presumed_source(engine::Loc at) override { return p_->presumed_source(at); }
  bool in_default_member_initializer() const override { return initializer_source.has_value(); }
  std::shared_ptr<const sema::OuterBlock> local_outer_block() override {
    return p_->local_block(item_, instantiating != EntityId::none ? instantiating : completing_class);
  }
  void use_outer_local(engine::Loc loc) override { p_->used_outer_locals_.emplace(loc.item, loc.offset); }
  std::vector<DeclId> visible_decls(ast::NameId name, std::span<const EntityId> directives = {},
                                    bool immediate_call = false) override {
    const auto& scope = initializer_source ? p_->ns_of(initializer_source->item) : from;
    auto filter = immediate_call ? Program::LookupNames::immediate_call : Program::LookupNames::all;
    return p_->visible_decls(p_->world().ins.names.spelling(name), namespace_lookup_item(),
                             namespace_lookup_includes_item(name), scope, directives, filter, /*innermost_only=*/false,
                             initializer_source ? EntityId::none : from_namespace);
  }
  std::vector<ast::DeclSema> friend_namespace_decls(EntityId ns, ast::NameId name) {
    std::vector<ast::DeclSema> declarations;
    const auto spelling = p_->world().ins.names.spelling(name);
    const auto item = namespace_lookup_item();
    const auto self = namespace_lookup_includes_item(name);
    const auto& path = p_->namespace_path(ns);
    const auto candidates = p_->compatibility() == ast::Compatibility::gcc
        ? p_->declared_in(spelling, path, item, self, /*inhabit=*/true)
        : p_->visible_decls(spelling, item, self, path, {}, Program::LookupNames::types, /*innermost_only=*/true);
    for (DeclId id : candidates)
      if (auto d = lookup_declaration(id); d && d->entity != EntityId::none && sema::Sema::is_type(d->kind))
        declarations.push_back(*d);
    return declarations;
  }
  // Name conflicts when introducing a template concern declarations that bind in this namespace
  // ([basic.scope.scope]), including direct using-declarations.
  bool namespace_binds_name(EntityId ns, ast::NameId name) {
    const auto declarations = p_->declared_in(p_->world().ins.names.spelling(name), p_->namespace_path(ns),
                                               namespace_lookup_item(), namespace_lookup_includes_item(name),
                                               /*inhabit=*/true);
    return std::ranges::any_of(declarations, [&](DeclId id) {
      auto d = lookup_declaration(id);
      return d && d->entity != EntityId::none;
    });
  }
  std::vector<ast::DeclSema> qualifier_decls(ast::NameId name, std::optional<EntityId> ns,
                                            std::span<const EntityId> directives, bool type_only) override {
    const auto spelling = p_->world().ins.names.spelling(name);
    const auto item = namespace_lookup_item();
    const auto self = namespace_lookup_includes_item();
    const auto& scope = initializer_source ? p_->ns_of(initializer_source->item) : from;
    const auto names = type_only ? Program::LookupNames::types : Program::LookupNames::qualifiers;
    const auto ids = ns ? p_->qualified_decls(spelling, p_->namespace_path(*ns), item, self, names,
                                            /*direct_only=*/false, /*expression_lookup=*/false, *ns)
                        : p_->visible_decls(spelling, item, self, scope, directives, names, /*innermost_only=*/false,
                                            initializer_source ? EntityId::none : from_namespace);
    std::vector<ast::DeclSema> declarations;
    for (DeclId id : ids)
      if (auto d = p_->decl_sema(id)) declarations.push_back(*d);
    return declarations;
  }
  std::optional<EntityId> namespace_named(ast::NameId name, std::span<const EntityId> directives = {}) override {
    for (DeclId d : visible_decls(name, directives))
      if (auto s = p_->decl_sema(d); s && s->kind == ast::DeclKind::namespace_) return s->entity;
    return std::nullopt;
  }
  std::vector<ast::DeclSema> namespace_members(EntityId ns, ast::NameId name, bool type_only = false,
                                               bool direct_only = false, bool immediate_call = false,
                                               bool expression_lookup = false) override {
    std::vector<ast::DeclSema> r;
    auto filter = type_only ? Program::LookupNames::types : Program::LookupNames::all;
    if (immediate_call) filter = Program::LookupNames::immediate_call;
    for (DeclId d : p_->qualified_decls(p_->world().ins.names.spelling(name), p_->namespace_path(ns),
                                       namespace_lookup_item(), namespace_lookup_includes_item(name),
                                       filter, direct_only, expression_lookup, ns))
      if (auto s = lookup_declaration(d); s && s->entity != EntityId::none) r.push_back(*s);
    return r;
  }
  std::vector<ast::DeclSema> adl_functions(EntityId ns, ast::NameId name, bool at_instantiation) override {
    if (at_instantiation || adl_at_point) return p_->adl_functions(ns, name, point(), false);
    if (initializer_source) return p_->adl_functions(ns, name, initializer_source->item, false);
    return p_->adl_functions(ns, name, item_, self_);
  }
  const sema::ClassRec* adl_class(EntityId c, bool at_instantiation) override {
    const bool distinct_specialization =
        completing_class != EntityId::none && c != completing_class && at_point &&
        p_->world().entities.rec(c).templ != EntityId::none;
    bool complete = (at_instantiation || adl_at_point || distinct_specialization) ? is_complete(c) :
        (completing_class != EntityId::none && completing_class == c) || is_complete_at_source(c);
    return complete ? p_->classes().find(c) : nullptr;
  }
  std::vector<DeclId> earlier_adl_friends(EntityId c, NameId name) override {
    const auto def = p_->class_items_.find(std::to_underlying(c));
    const u32 source = initializer_source ? initializer_source->item : item_;
    if (def == p_->class_items_.end() || p_->items().items[source].parent != def->second) return {};
    return p_->hidden_friends_before(p_->world().ins.names.spelling(name), source, def->second);
  }
  // The namespace unqualified lookup starts in: the item's, or the one a qualified declarator
  // names ([basic.lookup.unqual]/9).
  std::string from;
  EntityId from_namespace = EntityId::none;
  ast::DeclSema decl_sema(DeclId d) override {
    if (auto s = lookup_declaration(d)) return *s;
    return invalid_decl();
  }
  ast::DeclSema friend_decl(sema::Sema& caller, const ast::MemberRec& f, bool at_instantiation) override;
  std::optional<ast::DeclSema> written_member(EntityId f) override {
    // A class template specialization's defaulted comparison: its own declaration, completed.
    if (const auto found = p_->defaulted_comparisons_.find(f);
        found != p_->defaulted_comparisons_.end() && found->second.instance)
      return p_->completed_declaration(*found->second.instance);
    if (const auto decl = p_->member_decl(f)) return p_->decl_sema(*decl);
    // A defaulted comparison declared as a friend: its implicit exception specification.
    if (const auto found = p_->defaulted_comparisons_.find(f); found != p_->defaulted_comparisons_.end())
      return p_->decl_sema(found->second.decl);
    return std::nullopt;
  }
  std::optional<ast::DeclSema> visible_member_definition(EntityId f) override;
  std::optional<ast::DeclSema> class_friend(EntityId f) override { return p_->class_friend(f); }
  void use_allocation_function(EntityId f, bool aligned) override {
    auto& functions = p_->implicit_allocation_functions_;
    if (std::ranges::contains(functions, f)) return;
    if (aligned) {
      // Record the namespace path for ADL, even if source cannot name it yet. Visible lookup
      // consults the declarations at its point, independently of this identity map.
      p_->namespace_entity("std");
      p_->world().install_alignment_enum(p_->classes_);
    }
    functions.push_back(f);
  }
  void use_library_function(EntityId f) override {
    if (!std::ranges::contains(p_->library_functions_, f)) p_->library_functions_.push_back(f);
  }
  void use_template_parameter_object(EntityId e) override {
    if (!std::ranges::contains(p_->template_parameter_objects_, e)) p_->template_parameter_objects_.push_back(e);
  }
  void use_type_info(EntityId e, QualType type_info) override {
    if (!std::ranges::contains(p_->type_info_uses_, e)) p_->type_info_uses_.push_back(e);
    p_->type_info_class_ = type_info;
  }
  interp::Callee function_ir(EntityId f, bool& diagnosed_failure) override {
    if (special_member_exception) {
      if (const EntityId root = completion_root(); root != EntityId::none) {
        const auto& entities = p_->world().entities;
        for (EntityId s = entities.rec(f).scope; s != EntityId::none && !p_->is_namespace(s);
             s = entities.rec(s).scope) {
          if (s == root) return {.is_constexpr = p_->is_constexpr(f, point())};
          if (entities.rec(s).kind != sema::EntityKind::class_) break;
        }
      }
    }
    return p_->function_ir(f, point(), &diagnosed_failure);
  }
  sema::FunctionTypeDeduction deduced_type(EntityId f) override { return p_->deduced_type(f, point()); }
  std::vector<sema::DeductionGuide> deduction_guides(EntityId t) override { return p_->deduction_guides(t, point()); }
  std::optional<std::vector<ast::BaseSpec>> class_base_pattern(EntityId cls) override {
    return p_->class_base_pattern(cls);
  }
  sema::FunctionTypeDeduction generic_instance(EntityId spec, const sema::GenericClosure* known, const sema::GenericBinding&) override {
    return p_->generic_instance(spec, known, point());
  }
  void generic_defined(const sema::GenericClosure& g) override { p_->generic_defs_[std::to_underlying(g.call)] = g; }
  std::optional<interp::GlobalVar> global(EntityId v) override {
    const auto caller = point();
    const auto item = p_->complete_class_point(value_point(v));
    const std::optional<u32> diag_point = caller < item ? std::optional(caller) : std::nullopt;
    return p_->global(v, item, member_demand(item), diag_point);
  }
  bool is_constexpr(EntityId f) override { return p_->is_constexpr(f, point()); }
  bool is_immediate_function(EntityId f) override { return p_->is_immediate_function(f, point(), checking_template_body); }
  bool is_complete(EntityId c) override {
    // An enumerator initializer is read at its original class-member declaration, where the
    // enclosing class is incomplete ([class.mem.general]).
    if (replaying_scoped_enum != EntityId::none && c == instantiating) return false;
    if (layout_member_demand)
      return c == layout_member_demand->completing ||
             p_->is_complete(c, layout_member_demand->item, layout_member_demand->body, layout_member_demand->own);
    // A declaration replay uses the enclosing class's prefix at the written point.
    const u32 parent = p_->items().items[item_].parent;
    if (instantiating != EntityId::none &&
        (p_->named_nested_class(item_) || (parent != items::none && p_->named_nested_class(parent)))) {
      for (EntityId owner = instantiating; owner != EntityId::none && !p_->is_namespace(owner);
           owner = p_->world().entities.rec(owner).scope)
        if (owner == c) return false;
    }
    return at_point ? p_->is_complete(c, *at_point, true, true) : is_complete_at_item(c);
  }
  bool may_have_virtual_layouts() override { return p_->may_have_virtual_layouts(); }
  bool checking_default_member_initializer() const override { return checking_default_member; }
  std::optional<NodeId> replay_default_member(sema::Sema& caller, EntityId field, EntityId required_base,
                                              bool fallback = false) override;
  std::optional<NodeId> replay_function_default(sema::Sema& caller, const ast::DefaultArg& value,
                                                EntityId function, QualType parameter, u32 at) override;
  bool check_member_default_order(sema::Sema& caller, EntityId function, std::size_t parameter, u32 at) override {
    if (!class_default_argument_start) return true;
    const EntityId root = completion_root();
    if (root == EntityId::none) return true;
    const auto& entities = p_->world().entities;
    const auto& rec = entities.rec(function);
    if (rec.templ != EntityId::none) return true;
    bool same_root = false;
    for (EntityId s = rec.scope; s != EntityId::none && !p_->is_namespace(s); s = entities.rec(s).scope) {
      if (s == root) {
        same_root = true;
        break;
      }
      if (entities.rec(s).kind != sema::EntityKind::class_) break;
    }
    if (!same_root) return true;
    const auto starts = p_->member_default_starts_.find(function);
    if (starts == p_->member_default_starts_.end() || parameter >= starts->second.size() || !starts->second[parameter])
      return true;
    if (*starts->second[parameter] >= *class_default_argument_start) {
      caller.diag(at, Diag::default_arg_not_yet_defined);
      failed_class_completion_dependency = true;
      return false;
    }
    return true;
  }
  EntityId inheriting_constructor(EntityId cls, EntityId origin, std::span<const std::vector<EntityId>> paths,
                                 QualType type) override {
    return p_->inheriting_constructor(cls, origin, paths, type);
  }
  bool inheriting_constructor_deleted(EntityId ctor) override { return p_->inheriting_constructor_deleted(ctor); }
  bool defaults_pending(EntityId f, std::size_t parameter) override {
    const EntityId templ = p_->world().entities.rec(f).templ;
    auto tokens = p_->member_default_tokens_.find(f);
    if (tokens == p_->member_default_tokens_.end() && templ != EntityId::none) tokens = p_->member_default_tokens_.find(templ);
    return tokens != p_->member_default_tokens_.end() && parameter < tokens->second.size() && tokens->second[parameter];
  }
  std::optional<bool> replay_destructor_exception(sema::Sema& caller, EntityId cls, u32 at) override;
  std::optional<QualType> replay_member_exception(sema::Sema& caller, const ast::DeclSema& decl,
                                                 EntityId function, QualType type) override;
  std::optional<QualType> replay_exception_specification(sema::Sema& caller, const ast::DeclSema& decl,
                                                        EntityId function, QualType type, bool compare_primary);
  std::optional<QualType> replay_trailing_return(sema::Sema& caller, const ast::DeclSema& tmpl,
                                                 std::span<const ast::TemplateArg> args, QualType type) override;
  std::optional<ast::TemplateArg> replay_lambda_value_default(sema::Sema& caller, EntityId tmpl,
                                                             const ast::TemplateParamSema& param,
                                                             const sema::Bindings& args) override;
  bool deferred_exception(EntityId f) override {
    const auto slot = p_->member_exceptions_.find(f);
    return slot != p_->member_exceptions_.end() && slot->second.condition_tokens.has_value();
  }
  bool unresolved_special_member_exception(EntityId f) override {
    return p_->unresolved_special_member_exception(f);
  }
  std::optional<u32> default_instantiation_point;
  bool is_complete_at_source(EntityId c) override {
    // The initializer is a complete-class context at its member declaration, and of every
    // enclosing class ([class.mem.general]/8).
    if (initializer_source) {
      if (const EntityId root = completion_root(); root != completing_class && c != completing_class) {
        for (EntityId s = completing_class; s != EntityId::none && !p_->is_namespace(s);
             s = p_->world().entities.rec(s).scope)
          if (s == c) return is_complete_at_item(c);
      }
      return p_->is_complete(c, initializer_source->item, true);
    }
    return is_complete_at_item(c);
  }
  bool class_layout_uncertain(EntityId c) override {
    const auto* record = p_->classes().find(c);
    return record && p_->class_layout_uncertain(c, *record, point());
  }
  engine::Loc source_loc(engine::Loc loc, u32 offset) override {
    if (!initializer_source) return loc;
    const auto& dmi = *initializer_source;
    return {std::to_underlying(p_->id(dmi.item)), dmi.begin - p_->items().items[dmi.item].begin + offset};
  }
  bool in_type_trait_pattern() const override { return retain_type_trait_pattern; }
  // A replay owning the trait's tokens, where a concrete operand is judged at its written source.
  // An atom's satisfaction is not one: its concrete operands keep the check's own point.
  bool in_type_trait_replay() const override { return type_trait_demand.has_value(); }
  void record_dependent_type_trait_operand(engine::Loc loc) override {
    p_->dependent_type_trait_operands_.emplace(loc.item, loc.offset);
  }
  // Where a type trait whose operands were dependent where it is written is answered: the
  // replay's demand, or where an atomic constraint's satisfaction is checked ([temp.constr.atomic]).
  std::optional<u32> type_trait_demand_point() const {
    return satisfying_atom ? std::optional(point()) : type_trait_demand;
  }
  bool replaying_type_trait_operand(engine::Loc loc) override {
    return type_trait_demand_point() && dependent_type_trait_operand(loc);
  }
  // Whether the type trait at `loc` had dependent operands where its template defines it.
  bool dependent_type_trait_operand(engine::Loc loc) const {
    return p_->dependent_type_trait_operands_.contains({loc.item, loc.offset});
  }
  std::optional<bool> type_trait_at_demand(EntityId c, engine::Loc loc) override {
    // A generic lambda's specialization outside any template: a trait whose operands were
    // dependent in its body is answered at the end, as a function template's instantiation is.
    if (generic_at_end && dependent_type_trait_operand(loc)) return p_->is_complete(c, p_->end(), true, true);
    if (!replaying_type_trait_operand(loc)) return std::nullopt;
    return p_->is_complete(c, *type_trait_demand_point(), true, true);
  }
  bool generic_at_end = false;
  bool satisfying_atom = false;
  bool type_trait_instantiation_failed(EntityId e) override {
    const bool failed_assertion = p_->failed_class_assertions_.contains(e);
    observed_class_assertion_failure |= failed_assertion;
    const bool failed = failed_assertion || p_->failed_type_trait_instantiations_.contains(e) ||
                        p_->failed_member_class_instantiations_.contains(e);
    observed_type_trait_failure |= failed;
    return failed;
  }
  bool variable_instantiation_failed(EntityId v) override {
    const bool failed = p_->variable_instantiation_failed(v, value_point(v));
    observed_variable_instantiation_failure |= failed;
    return failed;
  }
  std::optional<ConstId> constant_value(EntityId v) override {
    const auto caller = point();
    const auto item = p_->complete_class_point(value_point(v));
    const std::optional<u32> diag_point = caller < item ? std::optional(caller) : std::nullopt;
    return p_->constant_value(v, item, member_demand(item), diag_point);
  }
  bool static_reference_target(EntityId v) override { return p_->static_reference_target(v, value_point(v)); }
  sema::ConstantCallEvaluation constant_call(sema::Sema& s, const sema::Ex& call) override {
    auto result = sema::Evaluator(s, *this).evaluate(call);
    return {result.value, result.reason, result.diagnosed_failure()};
  }
  sema::AliasCallPattern alias_call_pattern(EntityId e) override {
    auto it = p_->alias_call_patterns_.find(e);
    return it == p_->alias_call_patterns_.end() ? sema::AliasCallPattern{} : it->second.call;
  }
  std::optional<QualType> replay_alias_calls(sema::Sema& caller, const ast::DeclSema& alias,
                                            const sema::Bindings& args) override;
  bool instantiation_gave_up() override { return p_->instantiation_gave_up(); }
  std::optional<QualType> specialization_type(EntityId v) override { return p_->specialization_type(v, point()); }
  const std::vector<sema::Expansion>* pattern_expansions() override { return at_point ? p_->expansions(item_, 0) : nullptr; }
  std::optional<bool> satisfied(ConstId c) override { return p_->satisfied(c, point()); }
  std::span<const engine::DiagnosticNote> constraint_failure(ConstId c) override { return p_->constraint_failure(c); }
  std::optional<engine::Loc> diagnostic_declaration(EntityId entity) override { return p_->diagnostic_declaration(entity); }
  std::map<std::pair<u32, u32>, ConstId>* concept_normal_forms() override { return &p_->concept_normal_forms_; }
  std::optional<bool> explicit_value(ConstId c) override { return p_->explicit_value(c, point()); }
  void record_nested_constraint_operand(u32 begin, u32 end) override {
    p_->nested_constraint_operand_ends_.try_emplace(begin, end);
  }
  std::optional<u32> nested_constraint_operand_end(u32 begin) override {
    const auto end = p_->nested_constraint_operand_ends_.find(begin);
    return end == p_->nested_constraint_operand_ends_.end() ? std::nullopt : std::optional(end->second);
  }
  bool satisfaction_failed(ConstId c) override { return p_->satisfaction_failed(c); }
  bool value_dependent_member(EntityId v) override { return p_->is_value_dependent_member(v); }
  std::optional<ast::DeclSema> template_decl(EntityId t) override;
  std::optional<ast::DeclSema> replay_function_decl(EntityId function) override {
    return p_->replay_function_decl(function);
  }
  bool use_static_member(EntityId v, bool unevaluated) override {
    return p_->use_member(v, member_demand(value_point(v)), unevaluated);
  }
  std::optional<QualType> completed_static_member_array(EntityId v) override {
    return p_->completed_static_member_array(v, value_point(v));
  }
  std::vector<EntityId> defining_bases(EntityId c) override {
    std::vector<EntityId> r;
    if (auto b = p_->class_bases_.find(std::to_underlying(c)); b != p_->class_bases_.end())
      for (const sema::BaseRec& x : b->second) r.push_back(x.cls);
    return r;
  }
  bool explicit_specialization(EntityId c) override { return p_->explicitly_specialized(c, item_); }
  bool primary_current_instantiation(EntityId c) override { return p_->primary_current_instantiation(c); }
  std::span<const sema::BaseRec> defining_base_records(EntityId c) override {
    if (auto b = p_->class_bases_.find(std::to_underlying(c)); b != p_->class_bases_.end()) return b->second;
    if (auto b = p_->instantiating_bases_.find(c); b != p_->instantiating_bases_.end()) return b->second;
    return {};
  }
  std::span<const sema::BaseRec> instantiating_base_records(EntityId c) override {
    if (auto b = p_->instantiating_bases_.find(c); b != p_->instantiating_bases_.end()) return b->second;
    return {};
  }
  // The class's definition analyses its member items before their bodies, which ask this.
  bool dependent_member_using(EntityId c, ast::NameId name) override {
    const auto found = p_->dependent_member_usings_.find(std::to_underlying(c));
    return found != p_->dependent_member_usings_.end() && found->second.contains(name);
  }
  void static_local(EntityId v, QualType t, std::optional<ConstId> value, bool usable) override {
    p_->static_locals_[std::to_underlying(v)] = {t, value, usable};
  }
  std::optional<ast::DeclSema> earlier_member(ast::NameId name, bool type_only = false,
                                            std::vector<ast::DeclSema>* functions = nullptr) override {
    const items::Item& it = p_->items().items[item_];
    if (it.parent == items::none || p_->items().items[it.parent].kind != ItemKind::class_def) return std::nullopt;
    const EntityId owner = instantiating != EntityId::none ? instantiating : p_->class_entity(it.parent);
    auto found = members_before(it.parent, item_, owner, name, type_only, functions);
    // The member class whose base-clause is instantiated is declared by its class-head-name
    // ([basic.scope.pdecl]/7): `struct I : B<I>` names the specialization's own member.
    if (!found && defining_member_class != EntityId::none &&
        p_->world().entities.rec(defining_member_class).has_class_tag(name))
      if (const auto cell = p_->class_member_cells_.find(std::pair(item_, std::to_underlying(owner)));
          cell != p_->class_member_cells_.end())
        for (const ast::DeclSema& d : p_->world().ins.seqs.elements(cell->second.value.decls))
          if (d.entity == defining_member_class && d.kind == ast::DeclKind::class_) return d;
    return found;
  }
  std::optional<ast::DeclSema> enclosing_earlier_member(EntityId cls, ast::NameId name, bool type_only,
                                                       std::vector<ast::DeclSema>* functions) override {
    const auto key = std::to_underlying(cls);
    const auto definition = p_->class_items_.find(key);
    const auto pattern = p_->class_patterns_.find(key);
    if (definition == p_->class_items_.end() && pattern == p_->class_patterns_.end()) return std::nullopt;
    const u32 source = definition != p_->class_items_.end() ? definition->second : pattern->second;
    // The member of `cls` that contains this item: the nested class being defined.
    u32 limit = item_;
    while (limit != items::none && p_->items().items[limit].parent != source)
      limit = p_->items().items[limit].parent;
    if (limit == items::none) return std::nullopt;
    return members_before(source, limit, cls, name, type_only, functions);
  }
  // The declarations of `name` by the members of class item `cls_item` before its member `limit`.
  // A class declared there is a member only when it is nested in `owner` ([class.nest]): an
  // elaborated-type-specifier may also declare a namespace class.
  std::optional<ast::DeclSema> members_before(u32 cls_item, u32 limit, EntityId owner, ast::NameId name, bool type_only,
                                              std::vector<ast::DeclSema>* functions);
  // A declaration standing for a base member function a using-declaration introduced: its
  // template's, or one built from its record.
  ast::DeclSema introduced_declaration(const sema::MemberDeclRec& f);
  // A declaration standing for an enumerator a using-enum-declaration introduced ([enum.udecl]).
  ast::DeclSema introduced_enumerator(EntityId enumerator, QualType type);
  // The same for the members analysed so far of a class template specialization being instantiated.
  std::optional<ast::DeclSema> members_so_far(EntityId spec, ast::NameId name, bool type_only,
                                              std::vector<ast::DeclSema>* functions) {
    const u32 pattern = p_->class_patterns_.at(std::to_underlying(spec));
    const auto& items = p_->items().items;
    const auto pending = std::ranges::find_if(items[pattern].members, [&](u32 m) {
      return items[m].kind != ItemKind::access_spec && !p_->class_member_cells_.contains(std::pair(m, std::to_underlying(spec)));
    });
    const u32 limit = pending == items[pattern].members.end() ? items::none : *pending;
    // A later member of that name is part of the lookup set or hides what encloses the class: the
    // body cannot be instantiated yet.
    const auto spelling = p_->world().ins.names.spelling(name);
    if (std::ranges::any_of(pending, items[pattern].members.end(), [&](u32 m) {
          return std::ranges::any_of(items[m].names, [&](const items::DeclName& n) {
            return n.name == spelling && !(n.flags & items::name_flag::friend_);
          });
        }))
      named_pending_member = true;
    const EntityId saved = std::exchange(instantiating, spec);
    auto found = members_before(pattern, limit, spec, name, type_only, functions);
    instantiating = saved;
    return found;
  }
  bool named_pending_member = false;
  bool checking_template_body = false;
  // Past the closing brace of the class the item defines, that class is complete.
  bool own_class_complete = false;
  std::optional<u32> declaration_lookup_end;
  EntityId completing_class = EntityId::none;
  bool adl_at_point = false;
  bool special_member_exception = false;
  std::optional<u32> class_default_argument_start;
  bool failed_class_completion_dependency = false;
  // The original tokens when checking or replaying a default member initializer.
  std::optional<Program::Dmi> initializer_source;
  bool checking_default_member = false;  // the declaration's semantic check
  bool observed_enum_definition_failure = false;
  bool retain_type_trait_pattern = false;
  bool observed_type_trait_failure = false;
  bool observed_class_assertion_failure = false;
  bool observed_variable_instantiation_failure = false;
  std::optional<u32> type_trait_demand;
  struct RestoreTypeTraitPattern {
    AtItem& q;
    bool saved = q.retain_type_trait_pattern;
    ~RestoreTypeTraitPattern() { q.retain_type_trait_pattern = saved; }
  };
  // At the initializer, lookup can find this declaration in its own namespace. Supply the
  // written template during replay as well, since the specialization does not declare a name.
  struct InitializerTemplate {
    NameId name;
    DeclId declaration;
    const ast::DeclSema* pattern;
  };
  std::optional<InitializerTemplate> initializer_template;
  struct RestoreInitializerTemplate {
    AtItem& q;
    std::optional<InitializerTemplate> saved = q.initializer_template;
    ~RestoreInitializerTemplate() { q.initializer_template = saved; }
  };
  // In a class template's instantiation (#88): completeness and constant evaluation are answered
  // at its point of instantiation ([temp.point]); lookup stays at the item.
  std::optional<u32> at_point;
  std::optional<Program::MemberDemand> layout_member_demand;
  struct RestoreLayoutMemberDemand {
    AtItem& q;
    std::optional<Program::MemberDemand> saved = q.layout_member_demand;
    ~RestoreLayoutMemberDemand() { q.layout_member_demand = saved; }
  };
  EntityId instantiating = EntityId::none;  // the class specialization whose member this is
  // A member class of `instantiating` whose base-clause this instantiates (`instantiate_base`).
  EntityId defining_member_class = EntityId::none;
  EntityId replaying_scoped_enum = EntityId::none;
  // In a re-analysed operand: the offsets of calls that were dependent where it appears,
  // which argument-dependent lookup at the point of use completes ([temp.dep.candidate]).
  std::vector<u32> instantiation_calls;
  // A specialization's implicitly defined member, which has no pattern expression: each of its
  // calls also looks at the point of instantiation ([temp.dep.candidate]).
  bool instantiation_calls_all = false;
  bool dependent_call(sema::u32 offset) override {
    return instantiation_calls_all || std::ranges::contains(instantiation_calls, offset) ||
           (at_point && !initializer_source && p_->dependent_call(item_, offset, 0));
  }

private:
  std::optional<NodeId> replay_member_default(sema::Sema& caller, const ast::DefaultArg& value, EntityId function,
                                              QualType parameter);
  std::optional<std::size_t> member_default_index(EntityId cls, EntityId member, const ast::DefaultArg& value) const;
  struct DefinitionDefault {
    bool failed = false;     // diagnosed where the template defines it
    std::vector<u32> calls;  // dependent there ([temp.dep.candidate])
  };
  DefinitionDefault definition_default(u32 item, EntityId member, std::size_t parameter) const;
  static bool inherited_default_tokens(sema::Sema& replay, const pp::Region& region,
                                       const Program::Dmi& dmi, EntityId base);
  static bool inherited_default_arithmetic(sema::Sema& replay, NodeId root, EntityId base,
                                           const sema::ClassRec& record);

  // A replay sees the original namespace prefix and a complete enclosing class ([class.mem.general]).
  u32 namespace_lookup_item() const {
    return initializer_source ? initializer_source->item : declaration_lookup_end.value_or(item_);
  }
  bool namespace_lookup_includes_item(std::optional<NameId> name = std::nullopt) const {
    return !declaration_lookup_end && !initializer_source &&
           (self_ || (name && initializer_template && *name == initializer_template->name));
  }
  std::optional<ast::DeclSema> lookup_declaration(DeclId d) {
    if (initializer_template && initializer_template->declaration == d) return *initializer_template->pattern;
    return p_->decl_sema(d);
  }

  EntityId completion_root() const {
    if (completing_class == EntityId::none) return EntityId::none;
    EntityId root = completing_class;
    const auto& entities = p_->world().entities;
    for (EntityId s = entities.rec(root).scope; s != EntityId::none && !p_->is_namespace(s);
         s = entities.rec(s).scope) {
      if (entities.rec(s).kind == sema::EntityKind::class_) root = s;
      else break;
    }
    return root;
  }
  bool is_complete_at_item(EntityId c) {
    if (const EntityId root = completion_root(); root != EntityId::none) {
      if (c == completing_class || c == root) return true;
      for (EntityId s = p_->world().entities.rec(c).scope; s != EntityId::none && !p_->is_namespace(s);
           s = p_->world().entities.rec(s).scope) {
        if (s == root) {
          if (const auto def = p_->class_items_.find(std::to_underlying(root)); def != p_->class_items_.end())
            return p_->is_complete(c, p_->last_member(def->second), true, true);
          break;
        }
      }
    }
    return p_->is_complete(c, item_, self_, own_class_complete);
  }
  u32 value_point(EntityId v) const {
    const EntityId root = completion_root();
    if (root == EntityId::none || v == EntityId::none) return point();
    const auto& entities = p_->world().entities;
    EntityId scope = entities.rec(v).scope;
    if (entities.rec(v).kind == sema::EntityKind::enumerator) scope = entities.rec(scope).scope;
    bool inside = false;
    for (EntityId s = scope; s != EntityId::none && !p_->is_namespace(s); s = entities.rec(s).scope) {
      if (s == root) {
        inside = true;
        break;
      }
    }
    if (!inside) return point();
    const auto definition = p_->class_items_.find(std::to_underlying(root));
    // An implicit specialization has no defining item of its own. Its values are queried at
    // the specialization's demand point, while a written class sees its complete member list.
    return definition == p_->class_items_.end() ? point() : p_->last_member(definition->second);
  }
  Program::MemberDemand member_demand(u32 item) const {
    if (layout_member_demand) return *layout_member_demand;
    if (at_point) return {item};
    return {item, self_, own_class_complete, completing_class};
  }
  u32 point() const { return layout_member_demand ? layout_member_demand->item : at_point.value_or(item_); }
  Program* p_;
  u32 item_;
  bool self_;
};

// Keep the written form before replay can replace an immediate invocation or sizeof with a literal.
bool AtItem::inherited_default_tokens(sema::Sema& replay, const pp::Region& region,
                                      const Program::Dmi& dmi, EntityId base) {
  using enum Tk;
  auto tokens = std::span(region.tokens).subspan(dmi.begin, dmi.end - dmi.begin);
  if (dmi.braced) {
    if (tokens.size() < 2 || tokens.front().kind != l_brace || tokens.back().kind != r_brace) return false;
    tokens = tokens.subspan(1, tokens.size() - 2);
    if (!tokens.empty() && tokens.back().kind == comma) tokens = tokens.first(tokens.size() - 1);
  }
  Tk previous = eof;
  for (const auto token : tokens) {
    switch (token.kind) {
    case int_lit: case float_lit: {
      const auto& written = region.literal(token);
      if (written.bad || written.overflow || written.ud_suffix != lex::no_name) return false;
      break;
    }
    case identifier: {
      const auto name = replay.ins().names.intern(region.name(token));
      const auto member = replay.find_member(replay.current_class, name);
      if (!member || member->ambiguous || !member->field || member->owner != base) return false;
      break;
    }
    case l_paren:
      if (previous == identifier || previous == r_paren || previous == kw_this || lex::is_literal(previous)) return false;
      break;
    case r_paren: case kw_this: case arrow: case plus: case minus: case star: case slash: case percent:
      break;
    default:
      return false;
    }
    previous = token.kind;
  }
  return true;
}

bool AtItem::inherited_default_arithmetic(sema::Sema& replay, NodeId root, EntityId base,
                                          const sema::ClassRec& record) {
  const auto& tree = replay.ins().ast;
  const auto base_type = replay.types().pointer(replay.types().class_type(base));
  auto unparenthesized = [&](NodeId id) {
    while (id != NodeId::none && tree.is<ast::Paren>(id)) id = tree.get<ast::Paren>(id).operand.id;
    return id;
  };
  const auto field_read = [&](NodeId id) {
    id = unparenthesized(id);
    if (id == NodeId::none || !tree.is<ast::Member>(id)) return false;
    const auto member = tree.get<ast::Member>(id);
    if (!member.arrow || member.reference || member.info.category != ast::ValueCategory::lvalue ||
        member.field >= record.fields.size() || record.fields[member.field].entity != member.member ||
        !replay.types().is_arithmetic(member.info.type) ||
        sema::Types::is_volatile(replay.types().canonical(member.info.type))) return false;
    const auto object = unparenthesized(member.object.id);
    if (object == NodeId::none || !tree.is<ast::ImplicitConversion>(object)) return false;
    const auto adjusted = tree.get<ast::ImplicitConversion>(object);
    if (adjusted.conversion != ast::ConversionKind::derived_to_base || adjusted.function != base ||
        adjusted.info.type != base_type) return false;
    const auto self = unparenthesized(adjusted.operand.id);
    return self != NodeId::none && tree.is<ast::This>(self) && tree.get<ast::This>(self).info.type == *replay.this_type;
  };
  auto arithmetic = [&](const ast::ExprInfo& info) {
    return info.category == ast::ValueCategory::prvalue && replay.types().is_arithmetic(info.type);
  };
  std::vector<NodeId> pending{root};
  while (!pending.empty()) {
    NodeId id = pending.back();
    pending.pop_back();
    if (id == NodeId::none) return false;
    if (tree.is<ast::Literal>(id)) {
      if (!arithmetic(tree.get<ast::Literal>(id).info)) return false;
    } else if (tree.is<ast::ValueInit>(id)) {
      if (!arithmetic(tree.get<ast::ValueInit>(id).info)) return false;
    } else if (tree.is<ast::Paren>(id)) {
      const auto paren = tree.get<ast::Paren>(id);
      if (!arithmetic(paren.info)) return false;
      pending.push_back(paren.operand.id);
    } else if (tree.is<ast::Unary>(id)) {
      const auto unary = tree.get<ast::Unary>(id);
      if (!arithmetic(unary.info) || (unary.op != ast::UnaryOp::plus && unary.op != ast::UnaryOp::minus)) return false;
      pending.push_back(unary.operand.id);
    } else if (tree.is<ast::Binary>(id)) {
      const auto binary = tree.get<ast::Binary>(id);
      using enum ast::BinaryOp;
      if (!arithmetic(binary.info) ||
          (binary.op != add && binary.op != sub && binary.op != mul && binary.op != div && binary.op != rem))
        return false;
      pending.push_back(binary.rhs.id);
      pending.push_back(binary.lhs.id);
    } else if (tree.is<ast::ImplicitConversion>(id)) {
      const auto conversion = tree.get<ast::ImplicitConversion>(id);
      if (!arithmetic(conversion.info) || conversion.function != EntityId::none) return false;
      using enum ast::ConversionKind;
      switch (conversion.conversion) {
      case lvalue_to_rvalue:
        if (!field_read(conversion.operand.id)) return false;
        break;
      case integral: case floating: case floating_integral: case boolean:
        pending.push_back(conversion.operand.id);
        break;
      default:
        return false;
      }
    } else {
      return false;
    }
  }
  return true;
}

std::optional<NodeId> AtItem::replay_default_member(sema::Sema& caller, EntityId field, EntityId required_base,
                                                  bool fallback) {
  const auto dmi = p_->dmi(field);
  if (!dmi) return std::nullopt;
  const auto& entity = p_->world().entities.rec(field);
  const auto arguments = p_->class_args_.find(std::to_underlying(entity.scope));
  // The fold of a constant default, where an initialization selects it ([temp.inst]/3): a scalar
  // member, or an array of scalars, which keeps no value of its own at declaration
  // ([dcl.init.aggr]). A specialization's defaults and those whose value depends on being
  // constant-evaluated have none either. Other nonconstant forms remain #118.
  const auto& types = caller.types();
  const QualType field_type = dmi->type;
  const QualType element = types.innermost_array_element(field_type);
  if (fallback && (types.is_dependent(field_type) || !types.is_scalar(element))) return std::nullopt;
  if (fallback && types.is_member_pointer(element) && types.is_array(field_type)) return std::nullopt;
  if (dmi->invalid) return NodeId::none;
  const u32 offset = dmi->begin - p_->items().items[dmi->item].begin;
  AtItem source(*p_, dmi->item, false);
  source.own_class_complete = p_->items().items[dmi->item].kind == ItemKind::class_def;
  source.completing_class = entity.scope;
  source.initializer_source = *dmi;
  source.checking_default_member = checking_default_member;
  sema::Sema replay(p_->world(), caller.builder(), source, caller.diagnostics(), p_->id(dmi->item), offset);
  replay.current_class = entity.scope;
  replay.this_type = replay.types().pointer(replay.types().class_type(entity.scope));
  replay.unevaluated = caller.unevaluated;
  if (checking_default_member || arguments != p_->class_args_.end()) replay.template_scopes = p_->enclosing_heads(dmi->item);
  if (arguments != p_->class_args_.end()) {
    source.at_point = default_instantiation_point.value_or(point());
    replay.template_args = arguments->second;
  }
  replay.push_scope();
  const sema::Sema::DefaultMemberScope nested(replay, true);
  // [class.mem.general]/8 (CWG1397): the initializer is a complete-class context of each
  // enclosing class, so it cannot be used while one is still being defined.
  if (!checking_default_member && arguments == p_->class_args_.end() &&
      p_->enclosing_unpublished_class(dmi->item) != EntityId::none) {
    replay.diag(0, Diag::default_member_initializer_before_enclosing, entity.name);
    return NodeId::none;
  }

  const sema::ClassRec* base = nullptr;
  if (!checking_default_member && required_base != EntityId::none) {
    base = replay.class_rec(required_base);
    if (!base || !inherited_default_tokens(replay, p_->region(), *dmi, required_base)) {
      replay.diag(0, Diag::not_supported, Tk::equal);
      return NodeId::none;
    }
  }

  auto& active = p_->replaying_default_members_;
  if (!active.insert(field).second) {
    // [dcl.init.aggr]/13: only a potentially evaluated use can require this initializer again.
    if (caller.unevaluated) return replay.value_init(field_type, 0, 0).id;
    replay.diag(0, Diag::recursive_default_member_initializer, entity.name);
    return NodeId::none;
  }
  struct EndReplay {
    std::set<EntityId>& active;
    EntityId field;
    ~EndReplay() { active.erase(field); }
  } end_replay{active, field};

  Parser parser(p_->region(), dmi->begin, dmi->end, replay);
  parser.set_questions(source);
  const std::size_t diag_begin = replay.diag_count();
  const std::size_t end_diag_begin = p_->end_diags_.size();
  const auto instantiation_failed = [&] {
    return source.observed_enum_definition_failure ||
           !sema::no_errors(std::span(p_->end_diags_).subspan(end_diag_begin));
  };
  Ex init = parser.member_initializer(field_type, dmi->braced, dmi->form);
  if (instantiation_failed() || replay.has_error_since(diag_begin)) return NodeId::none;
  if (!init.ok() || !parser.at_end()) {
    if (parser.at_end()) replay.diag(parser.pos(), Diag::expected_expression);
    else replay.diag(parser.pos(), Diag::unexpected_token, parser.kind());
    return NodeId::none;
  }
  if (fallback) {
    const auto evaluated = sema::Evaluator(replay, source).evaluate_initializer(init);
    if (instantiation_failed()) return NodeId::none;
    // An `if consteval` saw constant evaluation: the value is the initializer's only where the
    // initialization is manifestly constant-evaluated ([expr.const], [stmt.if]).
    if (!evaluated.value || (evaluated.observed_constant_context && !caller.constant_reference_context))
      return std::nullopt;
    const auto value = evaluated.value;
    const Ex folded = replay.literal(sema::Types::unqualified(entity.type), *value, ast::ValueCategory::prvalue, 0, 0);
    return folded.id;
  }
  if (!checking_default_member && (replay.dependent(init) || !replay.closures.empty())) {
    replay.diag(0, Diag::not_supported, Tk::equal);
    return NodeId::none;
  }

  NodeId root = caller.builder().commit(ast::Child{init.id, 0}).id;
  if (base && !inherited_default_arithmetic(replay, root, required_base, *base)) {
    replay.diag(init.begin, Diag::not_supported, Tk::equal);
    return NodeId::none;
  }
  replay.check_immediate_addresses(root, init.begin);
  auto check = [&](this const auto& self, const ast::Red& node) -> void {
    if (node.is<ast::ConstantProbe>()) return;
    if (node.is<ast::DefaultMemberInit>()) return;  // a nested replay checked this child
    if (node.is<ast::Throw>()) {
      replay.diag(node.offset(), Diag::not_supported, Tk::kw_throw);
    } else if (node.is<ast::Materialize>() && node.get<ast::Materialize>().destructor != EntityId::none) {
      replay.diag(node.offset(), Diag::default_member_initializer_cleanup);
    }
    node.for_each_child(self);
  };
  if (!checking_default_member) check(ast::Red(replay.ins().ast, root, init.begin));
  if (replay.has_error_since(diag_begin)) return NodeId::none;
  caller.demands.insert(caller.demands.end(), replay.demands.begin(), replay.demands.end());
  caller.adopt_list_elements(replay);
  return init.id;
}


// [dcl.fct]/5: array and function parameter types can need adjustment after substitution.
QualType adjusted_parameter_type(sema::Types& types, QualType type) {
  if (types.is_array(type)) return types.add_cv(types.pointer(types.rec(type).inner), sema::Types::cv(type));
  if (types.is_function(type)) return types.pointer(type);
  return type;
}

std::optional<ast::DeclSema> AtItem::template_decl(EntityId t) {
  auto decl = p_->declaration(t, p_->end());
  const auto spec = p_->member_exceptions_.find(t);
  if (decl && spec != p_->member_exceptions_.end() && !spec->second.condition_tokens) {
    // Specialization uses the written bare noexcept. The declaration type used for
    // matching the member's out-of-class definition keeps its existing form.
    auto& types = p_->world().types;
    const auto f = types.rec(decl->type);
    decl->type = types.function(f.inner, f.params, f.variadic, f.linkage, f.fn_cv, f.fn_ref, true);
  }
  return decl;
}

ast::DeclSema AtItem::friend_decl(sema::Sema& caller, const ast::MemberRec& f, bool at_instantiation) {
  const auto item = p_->befriended_template_items_.find(p_->index(f.decl.item));
  if (item != p_->befriended_template_items_.end() && item->second) {
    const auto& rec = p_->world().entities.rec(f.entity);
    const EntityId scope = rec.scope;
    const u32 lookup = at_instantiation ? default_instantiation_point.value_or(point()) : namespace_lookup_item();
    const bool self = !at_instantiation && namespace_lookup_includes_item(rec.name);
    const auto name = p_->world().ins.names.spelling(rec.name);
    auto declarations = p_->declared_in(name, p_->namespace_path(scope), lookup, self, /*inhabit=*/true);
    std::ranges::sort(declarations, {}, [&](DeclId d) { return std::pair{p_->index(d.item), ast::number_of(d.ord)}; });
    std::vector<ast::DeclSema> matches;
    for (DeclId d : declarations)
      if (auto candidate = lookup_declaration(d); candidate && candidate->entity == f.entity)
        matches.push_back(*candidate);
    if (!matches.empty()) return caller.with_template_defaults(matches.back(), matches, scope);
  }
  if (auto s = p_->friend_decl(f)) return *s;
  return invalid_decl();
}

std::optional<QualType> AtItem::replay_alias_calls(sema::Sema& caller, const ast::DeclSema& alias,
                                                  const sema::Bindings& args) {
  const auto& pattern = p_->alias_call_patterns_.at(alias.entity);
  const auto& item = p_->items_->items[pattern.item];
  AtItem q(*p_, pattern.item, false);
  q.at_point = default_instantiation_point.value_or(point());
  q.type_trait_demand = q.at_point;
  const auto before = caller.diag_count();
  sema::Sema s(p_->world(), caller.builder(), q, caller.diagnostics(), p_->id(pattern.item), 0);
  s.replaying_type_default = caller.replaying_type_default;
  s.replaying_alias_type_arguments = pattern.call.qualified_type_arguments;
  const bool member = (alias.flags & sema::decl_flag::member) != 0;
  if (member) {
    s.current_class = p_->world().entities.rec(alias.entity).scope;
    s.template_scopes = p_->enclosing_heads(pattern.item);
    if (const auto outer = p_->class_args_.find(std::to_underlying(s.current_class)); outer != p_->class_args_.end()) {
      q.instantiating = s.current_class;
      s.template_args = outer->second;
    }
  }
  s.template_scopes.push_back(p_->world().ins.seqs.elements(alias.template_params));
  if (s.template_args.levels.size() < args.levels.size()) s.template_args.levels.resize(args.levels.size());
  for (std::size_t i = 0; i < args.levels.size(); ++i)
    if (!args.levels[i].empty()) s.template_args.levels[i] = args.levels[i];
  // Its lambdas' closure types are this specialization's ([temp.alias]/5), and its generic
  // lambdas are instantiated in it. With dependent arguments they are patterns (#1549).
  s.declaration_part = true;
  const bool dependent_args = std::ranges::any_of(args.levels, [&](const auto& level) {
    return std::ranges::any_of(level, [&](const auto& a) { return a && caller.dependent(*a); });
  });
  s.closure_patterns = dependent_args;
  Parser ps(*p_->r_, item.begin, item.begin + pattern.end, s);
  ps.set_questions(q);
  ps.seek(item.begin + pattern.begin);
  ps.namespace_alias_type = pattern.call.class_result;
  ps.member_alias_type = member;
  ps.replayed_member_alias_type = member;
  // Substitution stops at an invalid argument before a later argument can instantiate a class.
  ps.substituting_partial_arguments = pattern.call.qualified_type_arguments;
  try {
    auto type = ps.type_id();
    if (type && ps.at_end() && !s.has_error_since(before)) {
      if (!dependent_args && !s.closures.empty()) {
        auto& b = caller.builder();
        p_->replayed_closures(b.commit(b.seq(std::span<const ast::ClosureDef>(s.closures))), pattern.item);
      }
      return type;
    }
  } catch (const TooDeep&) {
    // The parser has already diagnosed its limit.
  }
  caller.diagnosed_constant_calls += s.diagnosed_constant_calls;
  return std::nullopt;
}

std::optional<QualType> AtItem::replay_member_exception(sema::Sema& caller, const ast::DeclSema& decl,
                                                        EntityId function, QualType type) {
  return replay_exception_specification(caller, decl, function, type, /*compare_primary=*/false);
}

std::optional<QualType> AtItem::replay_exception_specification(sema::Sema& caller, const ast::DeclSema& decl,
                                                              EntityId function, QualType type,
                                                              bool compare_primary) {
  if (p_->special_member_exception_tokens_.contains(function) ||
      p_->special_member_exception_types_.contains(function)) {
    const EntityId owner = p_->world().entities.rec(function).scope;
    if (auto* completion = p_->class_completion(owner)) {
      if (completion->active_exceptions.contains(function)) {
        caller.diag(0, Diag::recursive_noexcept);
        failed_class_completion_dependency = true;
        return std::nullopt;
      }
      if (p_->special_member_exception_tokens_.contains(function)) {
        if (auto* target = completion->target(owner))
          p_->bind_special_member_exception(target->cls, *target->record, *target->out, function);
      }
    }
    if (const auto resolved = p_->special_member_exception_types_.find(function);
        resolved != p_->special_member_exception_types_.end() && resolved->second)
      return *resolved->second;
  }
  const auto slot = p_->member_exceptions_.find(decl.entity);
  if (slot == p_->member_exceptions_.end()) return type;
  // A specialization declaration comparison needs the primary's specification ([except.spec]).
  if (!slot->second.condition_tokens) {  // bare `noexcept`
    if (!compare_primary && p_->explicitly_specialized(function, p_->end())) return type;
    auto& types = p_->world().types;
    const auto f = types.rec(type);
    return types.function(f.inner, f.params, f.variadic, f.linkage, f.fn_cv, f.fn_ref, true);
  }
  if (caller.in_discarded_constraint_operand) return type;  // [temp.constr.op]
  if (!compare_primary && p_->explicitly_specialized(function, p_->end())) return type;
  if (const auto cached = p_->resolved_member_exceptions_.find(function); cached != p_->resolved_member_exceptions_.end())
    return cached->second;
  const auto item = slot->second.item;
  const auto tokens = *slot->second.condition_tokens;
  // A member template's or a class template member's declaration in its class; a namespace-scope
  // function template is `decl` itself.
  const auto written = p_->member_decl(decl.entity);
  const bool member_of_class = (decl.flags & sema::decl_flag::member) != 0;
  if (member_of_class && !written) return std::nullopt;
  const auto& record = p_->world().entities.rec(function);
  auto& ins = p_->world().ins;
  ast::DeclSema member = decl;
  // A friend a class template defines: in the scope of the specialization that defines it (#259).
  const auto friend_of = (decl.flags & sema::decl_flag::friend_) ? p_->member_patterns_.find(std::to_underlying(decl.entity))
                                                                 : p_->member_patterns_.end();
  const bool class_friend = friend_of != p_->member_patterns_.end();
  const EntityId cls = member_of_class ? record.scope : class_friend ? friend_of->second.spec : EntityId::none;
  if (class_friend) {
    for (const ast::DeclSema& d : ins.seqs.elements(p_->class_member_sema(item, cls).decls))
      if (d.entity == decl.entity) member = d;
  } else if (written) {
    // An overload candidate may come from a declaration registered before its builder committed
    // the parameter lists. Read the committed declaration in this class specialization.
    const auto& cell = p_->member_patterns_.contains(std::to_underlying(decl.entity))
        ? p_->class_member_sema(item, record.scope)
        : p_->item_sema(item).value;
    member = ins.seqs.at(cell.decls, ast::number_of(written->ord));
  } else {
    // A namespace-scope function template: its declaration in the item that wrote the tokens.
    for (const ast::DeclSema& d : ins.seqs.elements(p_->item_sema(item).value.decls))
      if (d.entity == decl.entity) member = d;
  }
  const u32 item_begin = p_->items().items[item].begin;
  AtItem source(*p_, item, false);
  source.at_point = default_instantiation_point.value_or(point());
  if (cls != EntityId::none) source.completing_class = cls;
  const auto pattern = p_->member_exception_patterns_.find(item);
  if (pattern != p_->member_exception_patterns_.end()) {
    if (!pattern->second) return std::nullopt;
    if (pattern->second->dependent_type_traits) source.type_trait_demand = source.at_point;
  }
  // Errors in this instantiation are outside the immediate context of substitution
  // ([temp.deduct.general]). Preserve their original locations even inside a requirement.
  std::vector<engine::Diagnostic> instantiation_diags;
  struct PublishInstantiationDiagnostics {
    std::vector<engine::Diagnostic>& diagnostics;
    std::vector<engine::Diagnostic>& destination;
    ~PublishInstantiationDiagnostics() {
      for (engine::Diagnostic& diagnostic : diagnostics)
        if (!std::ranges::contains(destination, diagnostic)) destination.push_back(std::move(diagnostic));
    }
  } publish{instantiation_diags, p_->end_diags_};
  auto& diagnostics = source.type_trait_demand ? instantiation_diags : caller.diagnostics();
  sema::Sema replay(p_->world(), caller.builder(), source, diagnostics, p_->id(item), 0);
  if (pattern != p_->member_exception_patterns_.end()) {
    source.instantiation_calls = pattern->second->calls;
    replay.expansions_override = &pattern->second->expansions;
  }
  const auto before = replay.diag_count();
  if (class_friend) replay.current_class = cls;
  if (member_of_class) {
    replay.current_class = record.scope;
    // `this` points to the specialization's class, not to the class template's pattern.
    if (p_->this_type(decl)) {
      auto& types = p_->world().types;
      replay.this_type = types.pointer(types.add_cv(types.class_type(record.scope), types.rec(decl.type).fn_cv));
    }
  }
  replay.current_function = function;

  auto& active = p_->replaying_member_exceptions_;
  if (p_->too_deep(active.size(), item, tokens.first - item_begin)) return std::nullopt;
  if (!active.insert(function).second) {
    replay.diag(tokens.first - item_begin, Diag::recursive_noexcept);
    return std::nullopt;
  }
  struct EndReplay {
    std::set<EntityId>& active;
    EntityId function;
    ~EndReplay() { active.erase(function); }
  } end_replay{active, function};

  // The heads of the enclosing class templates, bound to the class specialization's arguments,
  // then the function template's own, bound to the specialization's; an ordinary member of a
  // class template has none of its own.
  auto head = ins.seqs.elements(member.template_params);
  const bool own_head = (member.flags & sema::decl_flag::template_) && !head.empty();
  const sema::u16 depth = head.empty() ? 0 : head.front().depth;
  replay.template_scopes = p_->enclosing_heads(item);
  if (own_head) replay.template_scopes.push_back(std::move(head));
  if (auto outer = p_->class_args_.find(std::to_underlying(class_friend ? cls : record.scope)); outer != p_->class_args_.end())
    replay.template_args = outer->second;
  if (own_head) {
    auto member_arguments = sema::Bindings::of(depth, record.args);
    replay.template_args.levels.resize(depth + 1);
    replay.template_args.levels[depth] = std::move(member_arguments.levels[depth]);
  }
  replay.push_scope();
  auto t = replay.templates();
  for (const auto& param : ins.seqs.elements(member.params)) {
    if (param.name == replay.no_name()) continue;
    if (replay.types().kind(param.type) == sema::TypeKind::pack_expansion) {
      replay.declare_param_pack(param.name);
      auto expansion = t.substitute_expansion(t.type_arg(param.type), replay.template_args);
      if (!expansion) {
        replay.diag(tokens.first - item_begin, Diag::not_supported, Tk::kw_noexcept);
        return std::nullopt;
      }
      for (const auto& element : *expansion)
        replay.declare_pack_element(param.name, adjusted_parameter_type(replay.types(), element.type));
      continue;
    }
    auto parameter = t.substitute(param.type, replay.template_args);
    if (!parameter) {
      replay.diag(tokens.first - item_begin, Diag::not_supported, Tk::kw_noexcept);
      return std::nullopt;
    }
    replay.declare_local(param.name, adjusted_parameter_type(replay.types(), *parameter),
                         sema::local_flag::parameter, 0, false);
  }

  Parser parser(p_->region(), item_begin, tokens.second, replay);
  parser.set_questions(source);
  parser.seek(tokens.first);
  Parser::Suffix exception;
  bool ok = true;
  bool nonthrowing = false;
  try {
    parser.exception_specifier(exception, ok);
    nonthrowing = ok && parser.noexcept_value(exception.noexcept_condition, ok);
  } catch (const TooDeep&) {
    return std::nullopt;
  }
  if (!ok || !parser.at_end() || replay.has_error_since(before)) return std::nullopt;
  caller.demands.insert(caller.demands.end(), replay.demands.begin(), replay.demands.end());
  const auto signature = replay.types().rec(type);
  auto resolved = replay.types().function(signature.inner, signature.params, signature.variadic, signature.linkage,
                                          signature.fn_cv, signature.fn_ref, nonthrowing);
  p_->resolved_member_exceptions_.emplace(function, resolved);
  return resolved;
}

// [temp.deduct.general]/7: a trailing return type is substituted with the specialization's
// arguments. One that names a dependent call or operator (`decltype(f(a))`) has no substitution
// pattern, so its tokens are read again in the template's scope, with the template parameters
// bound and the function parameters declared with their substituted types (#1884). An invalid
// type is a substitution failure: no type.
std::optional<QualType> AtItem::replay_trailing_return(sema::Sema& caller, const ast::DeclSema& tmpl,
                                                       std::span<const ast::TemplateArg> args, QualType type) {
  const auto slot = p_->trailing_returns_.find(tmpl.entity);
  auto& types = p_->world().types;
  if (slot == p_->trailing_returns_.end() ||
      (!slot->second.has_lambda && !types.is_dependent(types.rec(type).inner))) return type;
  auto& ins = p_->world().ins;
  const auto key = std::pair(tmpl.entity, ins.intern_seq(args).index);
  if (const auto cached = p_->resolved_trailing_returns_.find(key); cached != p_->resolved_trailing_returns_.end()) {
    if (!cached->second) return std::nullopt;
    const auto f = types.rec(type);
    return types.function(*cached->second, f.params, f.variadic, f.linkage, f.fn_cv, f.fn_ref, f.fn_noexcept);
  }
  const u32 item = slot->second.item;
  const auto tokens = slot->second.tokens;
  // The declaration that wrote the tokens, for its parameters' names: a member template's in its
  // class (#1893), a namespace-scope function template's in its item.
  const bool member_of_class = (tmpl.flags & sema::decl_flag::member) != 0;
  const EntityId cls = member_of_class ? p_->world().entities.rec(tmpl.entity).scope : EntityId::none;
  ast::DeclSema written = tmpl;
  if (member_of_class) {
    const auto member = p_->member_decl(tmpl.entity);
    if (!member) return type;
    const auto& cell = p_->member_patterns_.contains(std::to_underlying(tmpl.entity))
        ? p_->class_member_sema(item, cls)
        : p_->item_sema(item).value;
    written = ins.seqs.at(cell.decls, ast::number_of(member->ord));
  } else {
    for (const ast::DeclSema& d : ins.seqs.elements(p_->item_sema(item).value.decls))
      if (d.entity == tmpl.entity) written = d;
  }
  // A member's tokens are read in its class, with `this` ([expr.prim.this]/3) and the class
  // specialization's arguments, as its exception specification is (`replay_member_exception`).
  const auto enter_class = [&](sema::Sema& s) {
    if (!member_of_class) return;
    s.current_class = cls;
    if (p_->this_type(written)) {
      auto& types = p_->world().types;
      s.this_type = types.pointer(types.add_cv(types.class_type(cls), types.rec(written.type).fn_cv));
    }
  };
  auto head = ins.seqs.elements(written.template_params);
  if (head.empty()) return type;
  const u32 item_begin = p_->items().items[item].begin;
  const sema::u16 depth = head.front().depth;
  // The calls that were dependent in the pattern: argument-dependent lookup for them is at the
  // point of instantiation ([temp.dep.candidate]).
  auto calls = p_->trailing_return_calls_.find(tmpl.entity);
  if (calls == p_->trailing_return_calls_.end()) {
    AtItem pattern_source(*p_, item, false);
    std::vector<engine::Diagnostic> pattern_diagnostics;
    sema::Sema pattern(p_->world(), caller.builder(), pattern_source, pattern_diagnostics, p_->id(item), 0);
    enter_class(pattern);
    if (member_of_class) {
      if (auto outer = p_->class_args_.find(std::to_underlying(cls)); outer != p_->class_args_.end())
        pattern.template_args = outer->second;
    }
    pattern.template_scopes = p_->enclosing_heads(item);
    pattern.template_scopes.push_back(std::vector<ast::TemplateParamSema>(head.begin(), head.end()));
    pattern.push_scope();
    for (const auto& param : ins.seqs.elements(written.params)) {
      if (param.name == pattern.no_name()) continue;
      if (pattern.types().kind(param.type) == sema::TypeKind::pack_expansion) pattern.declare_param_pack(param.name);
      else pattern.declare_local(param.name, param.type, sema::local_flag::parameter, 0, false);
    }
    Parser pattern_parser(p_->region(), item_begin, tokens.second, pattern);
    pattern_parser.set_questions(pattern_source);
    pattern_parser.seek(tokens.first);
    try {
      (void)pattern_parser.trailing_return_type();
    } catch (const TooDeep&) {
      return std::nullopt;
    }
    calls = p_->trailing_return_calls_.emplace(tmpl.entity, std::move(pattern.dependent_calls)).first;
  }
  AtItem source(*p_, item, false);
  source.at_point = default_instantiation_point.value_or(point());
  source.instantiation_calls = calls->second;
  if (cls != EntityId::none) source.completing_class = cls;
  std::vector<engine::Diagnostic> diagnostics;
  sema::Sema replay(p_->world(), caller.builder(), source, diagnostics, p_->id(item), 0);
  enter_class(replay);
  const auto before = replay.diag_count();
  auto& active = p_->replaying_trailing_returns_;
  if (p_->too_deep(active.size(), item, tokens.first - item_begin)) return std::nullopt;
  if (!active.insert(key).second) return std::nullopt;  // its own return type ([temp.inst]/16)
  struct EndReplay {
    std::set<std::pair<EntityId, u32>>& active;
    std::pair<EntityId, u32> key;
    ~EndReplay() { active.erase(key); }
  } end_replay{active, key};
  replay.template_scopes = p_->enclosing_heads(item);
  replay.template_scopes.push_back(std::vector<ast::TemplateParamSema>(head.begin(), head.end()));
  if (member_of_class) {
    if (auto outer = p_->class_args_.find(std::to_underlying(cls)); outer != p_->class_args_.end())
      replay.template_args = outer->second;
  }
  auto bound = sema::Bindings::of(depth, args);
  replay.template_args.levels.resize(depth + 1);
  replay.template_args.levels[depth] = std::move(bound.levels[depth]);
  replay.push_scope();
  auto t = replay.templates();
  for (const auto& param : ins.seqs.elements(written.params)) {
    if (param.name == replay.no_name()) continue;
    if (replay.types().kind(param.type) == sema::TypeKind::pack_expansion) {
      replay.declare_param_pack(param.name);
      auto expansion = t.substitute_expansion(t.type_arg(param.type), replay.template_args);
      if (!expansion) return std::nullopt;
      for (const auto& element : *expansion)
        replay.declare_pack_element(param.name, adjusted_parameter_type(replay.types(), element.type));
      continue;
    }
    auto parameter = t.substitute(param.type, replay.template_args);
    if (!parameter) return std::nullopt;
    replay.declare_local(param.name, adjusted_parameter_type(replay.types(), *parameter), sema::local_flag::parameter, 0,
                         false);
  }
  Parser parser(p_->region(), item_begin, tokens.second, replay);
  parser.set_questions(source);
  std::vector<engine::Diagnostic> lambda_body_diagnostics;
  parser.preserve_lambda_body_diagnostics(lambda_body_diagnostics);
  parser.seek(tokens.first);
  std::optional<QualType> ret;
  try {
    ret = parser.trailing_return_type();
  } catch (const TooDeep&) {
    return std::nullopt;
  }
  p_->publish_lambda_body_diagnostics(diagnostics, lambda_body_diagnostics);
  if (!ret || !parser.at_end() || replay.has_error_since(before) || replay.types().is_dependent(*ret)) ret = std::nullopt;
  else caller.demands.insert(caller.demands.end(), replay.demands.begin(), replay.demands.end());
  p_->resolved_trailing_returns_.emplace(key, ret);
  if (!ret) return std::nullopt;
  const auto f = types.rec(type);
  return types.function(*ret, f.params, f.variadic, f.linkage, f.fn_cv, f.fn_ref, f.fn_noexcept);
}

std::optional<ast::TemplateArg> AtItem::replay_lambda_value_default(sema::Sema& caller, EntityId tmpl,
                                                                  const ast::TemplateParamSema& param,
                                                                  const sema::Bindings& args) {
  const auto found = p_->lambda_value_defaults_.find({tmpl, param.index});
  if (found == p_->lambda_value_defaults_.end()) return std::nullopt;
  std::vector<ast::TemplateArg> prior;
  for (sema::u16 i = 0; i < param.index; ++i) {
    const auto arg = args.at(param.depth, i);
    if (!arg) return std::nullopt;
    if (p_->world().arg_dependent(*arg)) return param.default_;
    prior.push_back(*arg);
  }
  auto& ins = p_->world().ins;
  const auto key = std::tuple(tmpl, param.index, ins.intern_seq(std::span<const ast::TemplateArg>(prior)).index);
  const auto& site = found->second;
  const u32 item_begin = p_->items().items[site.item].begin;
  auto& active = p_->replaying_lambda_value_defaults_;
  if (p_->too_deep(active.size(), site.item, site.tokens.first - item_begin) || !active.insert(key).second)
    return std::nullopt;
  struct EndReplay {
    std::set<std::tuple<EntityId, sema::u16, u32>>& active;
    std::tuple<EntityId, sema::u16, u32> key;
    ~EndReplay() { active.erase(key); }
  } end_replay{active, key};

  const auto& cell = p_->item_sema(site.item).value;
  const auto declarations = ins.seqs.elements(cell.decls);
  const auto written = std::ranges::find(declarations, tmpl, &ast::DeclSema::entity);
  if (written == declarations.end()) return std::nullopt;
  auto head = ins.seqs.elements(written->template_params);
  if (head.size() <= param.index) return std::nullopt;
  // Read the default in its declaring head, even after a redeclaration changes parameter names.
  head.resize(param.index);
  AtItem source(*p_, site.item, false);
  source.at_point = default_instantiation_point.value_or(point());
  std::vector<engine::Diagnostic> diagnostics;
  sema::Sema replay(p_->world(), caller.builder(), source, diagnostics, p_->id(site.item), 0);
  replay.template_scopes.push_back(std::move(head));
  replay.template_args = args;
  const auto type = replay.templates().substitute(param.type, args);
  if (!type) return std::nullopt;

  Parser parser(p_->region(), item_begin, site.tokens.second, replay);
  parser.set_questions(source);
  std::vector<engine::Diagnostic> lambda_body_diagnostics;
  parser.preserve_lambda_body_diagnostics(lambda_body_diagnostics);
  parser.seek(site.tokens.first);
  Ex expression;
  std::optional<ConstId> value;
  QualType target = *type;
  try {
    expression = parser.template_argument_expression(/*replay_layout=*/false, target);
    if (expression.ok() && param.placeholder != ast::Placeholder::none)
      target = sema::Types::unqualified(replay.rvalue(expression).type());
    if (expression.ok()) value = parser.template_value(expression, target);
  } catch (const TooDeep&) {
    return std::nullopt;
  }
  p_->publish_lambda_body_diagnostics(diagnostics, lambda_body_diagnostics);
  if (!value || !parser.at_end() || replay.has_error_since(0)) return std::nullopt;
  caller.demands.insert(caller.demands.end(), replay.demands.begin(), replay.demands.end());
  return ast::TemplateArg{ast::TemplateArgKind::value, replay.types().canonical(target), *value};
}

std::optional<bool> AtItem::replay_destructor_exception(sema::Sema& caller, EntityId cls, u32 at) {
  auto* completion = p_->class_completion(cls);
  auto result = completion ? p_->resolve_destructor_exception(*completion, cls, &caller, at) : std::nullopt;
  failed_class_completion_dependency |= !result;
  return result;
}

std::optional<NodeId> AtItem::replay_function_default(sema::Sema& caller, const ast::DefaultArg& value,
                                                       EntityId function, QualType parameter, u32 at) {
  const auto specialization = p_->world().entities.rec(function);
  if (auto* completion = p_->class_completion(specialization.scope)) {
    const u32 begin = p_->items().items[p_->index(value.source)].begin + value.source_begin;
    // A member template's default is the template's, instantiated for each call ([temp.inst]/12).
    const bool templated = specialization.templ != EntityId::none;
    const EntityId owner = templated ? specialization.templ : function;
    if (auto pending = completion->defaults.find({owner, begin}); pending != completion->defaults.end()) {
      // A member template's default that uses itself is diagnosed where a call instantiates it.
      if (templated && pending->second.state == Program::ReplayState::active) return std::nullopt;
      if (!templated && class_default_argument_start &&
          (completing_class == completion->cls || completion->targets.contains(completing_class) ||
           completion_root() == completion->cls) &&
          begin >= *class_default_argument_start) {
        caller.diag(at, Diag::default_arg_not_yet_defined);
        failed_class_completion_dependency = true;
        return NodeId::none;
      }
      const NodeId result = p_->resolve_member_default(*completion, owner, pending->second, &caller, at);
      if (result == NodeId::none) {
        failed_class_completion_dependency = true;
        return NodeId::none;
      }
      if (!templated) return caller.builder().adopt(result);
    }
  }
  if (specialization.templ == EntityId::none && specialization.scope != EntityId::none &&
      p_->class_args_.contains(std::to_underlying(specialization.scope)))
    return replay_member_default(caller, value, function, parameter);
  if (specialization.templ == EntityId::none) return std::nullopt;
  // A function template, or a member template of a class (of a class template specialization,
  // whose arguments bind the enclosing levels, [temp.mem]).
  const bool member = !p_->is_namespace(specialization.scope);
  const auto outer = member ? p_->class_args_.find(std::to_underlying(specialization.scope)) : p_->class_args_.end();
  // A member template of the current instantiation, in the template's definition: its class's
  // parameters are unbound until the call is instantiated.
  if (member && outer == p_->class_args_.end() && caller.in_pattern() &&
      caller.types().is_dependent(caller.types().class_type(specialization.scope)))
    return std::nullopt;
  const u32 item = p_->index(value.source);
  const auto& written = p_->items().items[item];
  auto& seqs = p_->world().ins.seqs;
  const auto declarations = seqs.elements(outer != p_->class_args_.end()
                                              ? p_->class_member_sema(item, specialization.scope).decls
                                              : p_->item_sema(item).value.decls);
  const auto decl = std::ranges::find(declarations, specialization.templ, &ast::DeclSema::entity);
  if (decl == declarations.end()) return std::nullopt;

  AtItem source(*p_, item, false);
  if (!member) source.from = p_->namespace_path(specialization.scope);
  else source.completing_class = specialization.scope;
  source.at_point = default_instantiation_point.value_or(point());
  source.instantiation_calls = seqs.elements(value.dependent_calls);
  sema::Sema replay(p_->world(), caller.builder(), source, caller.diagnostics(), value.source, 0);
  replay.unevaluated = caller.unevaluated;
  replay.immediate_context = caller.immediate_context || caller.is_consteval(function);
  replay.constant_reference_context = caller.constant_reference_context;
  replay.trial_initializer = caller.trial_initializer;
  const auto params = seqs.elements(decl->template_params);
  if (params.empty()) return std::nullopt;
  if (member) {
    replay.current_class = specialization.scope;
    replay.template_scopes = p_->enclosing_heads(item);
  }
  replay.template_scopes.push_back(params);
  replay.template_args = sema::Bindings::of(params.front().depth, specialization.args);
  if (outer != p_->class_args_.end()) {
    sema::Bindings all = outer->second;
    all.levels.resize(params.front().depth + 1);
    all.levels[params.front().depth] = replay.template_args.levels[params.front().depth];
    replay.template_args = std::move(all);
  }
  // In a template's definition, a call with dependent template arguments (`p.string<C>()`)
  // instantiates the default when the call is instantiated ([temp.inst]/12): it stays dependent
  // (#2596).
  if (caller.in_pattern() && std::ranges::any_of(replay.template_args.levels, [&](const auto& level) {
        return std::ranges::any_of(level, [&](const auto& a) { return a && caller.dependent(*a); });
      }))
    return std::nullopt;
  replay.push_scope();
  const auto written_params = seqs.elements(decl->params);
  auto default_param = std::ranges::find_if(written_params, [&](const ast::ParamSema& param) {
    if (param.default_arg == NodeId::none) return false;
    const auto arg = p_->world().ins.ast.get<ast::DefaultArg>(param.default_arg);
    return arg.source == value.source && arg.source_begin == value.source_begin && arg.source_end == value.source_end;
  });
  // A member's default waits for its complete class: the class's record keeps it.
  if (default_param == written_params.end() && member)
    if (const auto index = member_default_index(specialization.scope, specialization.templ, value);
        index && *index < written_params.size())
      default_param = written_params.begin() + std::ptrdiff_t(*index);
  if (default_param == written_params.end()) return std::nullopt;
  if (outer != p_->class_args_.end()) {
    auto definition = definition_default(item, specialization.templ, std::size_t(default_param - written_params.begin()));
    if (definition.failed) return NodeId::none;
    if (source.instantiation_calls.empty()) source.instantiation_calls = std::move(definition.calls);
  }
  for (const auto& param : std::ranges::subrange(written_params.begin(), default_param + 1)) {
    if (param.name == replay.no_name()) continue;
    const auto type = replay.templates().substitute(param.type, replay.template_args);
    if (!type) return std::nullopt;
    replay.declare_local(param.name, adjusted_parameter_type(replay.types(), *type),
                         sema::local_flag::parameter | sema::local_flag::default_argument_parameter, 0, false);
  }

  auto& active = p_->replaying_function_defaults_;
  const auto key = std::tuple{function, value.source, value.source_begin};
  if (!active.insert(key).second) {
    replay.diag(value.source_begin, Diag::default_arg_recursive);
    return NodeId::none;
  }
  // [temp.inst]/16: each default instantiating another counts toward the limit.
  if (p_->too_deep(active.size(), item, value.source_begin)) {
    active.erase(key);
    return NodeId::none;
  }
  struct EndReplay {
    decltype(active) set;
    decltype(key) entry;
    ~EndReplay() { set.erase(entry); }
  } end_replay{active, key};

  Parser parser(p_->region(), written.begin, written.begin + value.source_end, replay);
  parser.set_questions(source);
  parser.seek(written.begin + value.source_begin);
  const auto previous_diags = replay.diag_count();
  NodeId result;
  try {
    result = parser.default_argument(parameter);
  } catch (const TooDeep&) {
    return NodeId::none;
  }
  // The instantiation limit was reported where it was reached.
  if (replay.has_error_since(previous_diags) || p_->instantiation_gave_up()) return NodeId::none;
  if (result == NodeId::none || !parser.at_end() || !replay.closures.empty() ||
      caller.builder().get<ast::DefaultArg>(result).source_end != 0) {
    replay.diag(value.source_begin, Diag::default_arg_dependent);
    return NodeId::none;
  }
  if (replay.needs_immediate_reference_check()) {
    const auto arg = caller.builder().get<ast::DefaultArg>(result).arg;
    const NodeId root = caller.builder().commit(ast::Child{arg.id, 0}).id;
    replay.check_immediate_addresses(root, value.source_begin);
    if (replay.has_error_since(previous_diags)) return NodeId::none;
  }
  caller.retain_immediate_functions(replay);
  caller.demands.insert(caller.demands.end(), replay.demands.begin(), replay.demands.end());
  return result;
}

// Which parameter of `member` of class `cls` has the default written at `value`'s tokens.
std::optional<std::size_t> AtItem::member_default_index(EntityId cls, EntityId member, const ast::DefaultArg& value) const {
  const sema::ClassRec* record = p_->classes_.find(cls);
  if (!record) return std::nullopt;
  const auto m = std::ranges::find(record->members, member, &sema::MemberDeclRec::entity);
  if (m == record->members.end()) return std::nullopt;
  const auto slot = std::ranges::find_if(m->defaults, [&](NodeId d) {
    if (d == NodeId::none) return false;
    const auto written = p_->world().ins.ast.get<ast::DefaultArg>(d);
    return written.source == value.source && written.source_begin == value.source_begin;
  });
  if (slot == m->defaults.end()) return std::nullopt;
  return std::size_t(slot - m->defaults.begin());
}

// The template's definition's analysis of the default of parameter `parameter` of `member`, a
// member of a specialization declared in member item `item`: none when that analysis failed,
// and was diagnosed. It records the calls that were dependent there, which argument-dependent
// lookup completes at the point of instantiation ([temp.dep.candidate]).
AtItem::DefinitionDefault AtItem::definition_default(u32 item, EntityId member, std::size_t parameter) const {
  const sema::ClassRec* pattern = p_->classes_.find(p_->class_entity(p_->items().items[item].parent));
  const auto declared = p_->member_decl(member);
  if (!pattern || !declared) return {};  // nothing to consult: replay as written
  for (const sema::MemberDeclRec& m : pattern->members) {
    if (p_->member_decl(m.entity) != declared) continue;
    if (parameter >= m.defaults.size() || m.defaults[parameter] == NodeId::none) return {.failed = true, .calls = {}};
    const auto& ins = p_->world().ins;
    return {.failed = false, .calls = ins.seqs.elements(ins.ast.get<ast::DefaultArg>(m.defaults[parameter]).dependent_calls)};
  }
  return {};
}

// A default argument of a member function of class template specialization `function`'s class,
// instantiated for the call that uses it ([temp.inst]/12): its tokens analysed again in its
// member's item, with the class's arguments bound and every member declared
// ([class.mem.general]), names looked up as in the specialization's member declarations.
std::optional<NodeId> AtItem::replay_member_default(sema::Sema& caller, const ast::DefaultArg& value,
                                                     EntityId function, QualType parameter) {
  const EntityId cls = p_->world().entities.rec(function).scope;
  const auto found = member_default_index(cls, function, value);
  if (!found) return std::nullopt;
  const std::size_t index = *found;
  const u32 item = p_->index(value.source);
  const auto& written = p_->items().items[item];
  auto& seqs = p_->world().ins.seqs;
  const auto declarations = seqs.elements(p_->class_member_sema(item, cls).decls);
  const auto decl = std::ranges::find(declarations, function, &ast::DeclSema::entity);
  if (decl == declarations.end()) return std::nullopt;
  const auto params = seqs.elements(decl->params);
  if (index >= params.size()) return std::nullopt;

  AtItem source(*p_, item, false);
  source.at_point = default_instantiation_point.value_or(point());
  source.completing_class = cls;
  // A default its template's definition could not analyse was diagnosed there.
  auto definition = definition_default(item, function, index);
  if (definition.failed) return NodeId::none;
  source.instantiation_calls = std::move(definition.calls);
  sema::Sema replay(p_->world(), caller.builder(), source, caller.diagnostics(), value.source, 0);
  replay.unevaluated = caller.unevaluated;
  replay.immediate_context = caller.immediate_context || caller.is_consteval(function);
  replay.constant_reference_context = caller.constant_reference_context;
  replay.trial_initializer = caller.trial_initializer;
  replay.current_class = cls;
  replay.template_scopes = p_->enclosing_heads(item);
  replay.template_args = p_->class_args_.at(std::to_underlying(cls));
  replay.push_scope();
  for (const auto& param : std::span(params).first(index + 1))
    if (param.name != replay.no_name())
      replay.declare_local(param.name, param.type,
                           sema::local_flag::parameter | sema::local_flag::default_argument_parameter, 0, false);

  auto& active = p_->replaying_function_defaults_;
  const auto key = std::tuple{function, value.source, value.source_begin};
  if (!active.insert(key).second) {
    replay.diag(value.source_begin, Diag::default_arg_recursive);
    return NodeId::none;
  }
  // [temp.inst]/16: each default instantiating another counts toward the limit.
  if (p_->too_deep(active.size(), item, value.source_begin)) {
    active.erase(key);
    return NodeId::none;
  }
  struct EndReplay {
    decltype(active) set;
    decltype(key) entry;
    ~EndReplay() { set.erase(entry); }
  } end_replay{active, key};

  Parser parser(p_->region(), written.begin, written.begin + value.source_end, replay);
  parser.set_questions(source);
  parser.seek(written.begin + value.source_begin);
  const auto previous_diags = replay.diag_count();
  NodeId result;
  try {
    result = parser.default_argument(parameter);
  } catch (const TooDeep&) {
    return NodeId::none;
  }
  // The instantiation limit was reported where it was reached.
  if (replay.has_error_since(previous_diags) || p_->instantiation_gave_up()) return NodeId::none;
  if (result == NodeId::none || !parser.at_end()) {
    if (parser.at_end()) replay.diag(parser.pos(), Diag::expected_expression);
    else replay.diag(parser.pos(), Diag::unexpected_token, parser.kind());
    return NodeId::none;
  }
  if (!replay.closures.empty() || caller.builder().get<ast::DefaultArg>(result).source_end != 0) {
    replay.diag(value.source_begin, Diag::default_arg_dependent);
    return NodeId::none;
  }
  if (replay.needs_immediate_reference_check()) {
    const auto arg = caller.builder().get<ast::DefaultArg>(result).arg;
    const NodeId root = caller.builder().commit(ast::Child{arg.id, 0}).id;
    replay.check_immediate_addresses(root, value.source_begin);
    if (replay.has_error_since(previous_diags)) return NodeId::none;
  }
  caller.retain_immediate_functions(replay);
  caller.demands.insert(caller.demands.end(), replay.demands.begin(), replay.demands.end());
  return result;
}

// Sema's questions in an instantiation of the function template that item `item` defines, at
// the end of the translation unit (§B6.2). Unqualified names are looked up at the template's own
// item, as its definition was ([temp.res], [temp.nondep]); argument-dependent lookup for the
// calls that were dependent, completeness and constant evaluation are answered at the end.
// (Fable's decision on #88 asks non-dependent constructs at the template's context; the end
// answers the same unless a later declaration changes them, which [temp.res.general]/6 makes
// ill-formed, no diagnostic required.)
class AtInstantiation final : public sema::Questions {
public:
  AtInstantiation(Program& p, u32 item) : p_(&p), item_(item), at_(p, item, true) {
    at_.default_instantiation_point = p.end();
  }
  bool exceptions_enabled() const override { return p_->exceptions_enabled(); }
  bool rtti_enabled() const override { return p_->rtti_enabled(); }
  ast::Compatibility compatibility() const override { return p_->compatibility(); }
  sema::AliasCallPattern alias_call_pattern(EntityId e) override { return at_.alias_call_pattern(e); }
  EntityId enclosing_namespace() override { return at_.enclosing_namespace(); }
  std::optional<QualType> replay_alias_calls(sema::Sema& caller, const ast::DeclSema& alias,
                                           const sema::Bindings& args) override {
    return at_.replay_alias_calls(caller, alias, args);
  }
  bool checking_default_member_initializer() const override { return at_.checking_default_member_initializer(); }
  std::optional<NodeId> replay_default_member(sema::Sema& caller, EntityId field, EntityId required_base,
                                              bool fallback) override {
    return at_.replay_default_member(caller, field, required_base, fallback);
  }
  std::optional<NodeId> replay_function_default(sema::Sema& caller, const ast::DefaultArg& value,
                                                EntityId function, QualType parameter, u32 at) override {
    return at_.replay_function_default(caller, value, function, parameter, at);
  }
  bool check_member_default_order(sema::Sema& caller, EntityId function, std::size_t parameter, u32 at) override {
    return at_.check_member_default_order(caller, function, parameter, at);
  }
  bool defaults_pending(EntityId f, std::size_t parameter) override { return at_.defaults_pending(f, parameter); }
  EntityId inheriting_constructor(EntityId cls, EntityId origin, std::span<const std::vector<EntityId>> paths,
                                 QualType type) override {
    return at_.inheriting_constructor(cls, origin, paths, type);
  }
  bool inheriting_constructor_deleted(EntityId ctor) override { return at_.inheriting_constructor_deleted(ctor); }
  std::optional<bool> replay_destructor_exception(sema::Sema& caller, EntityId cls, u32 at) override {
    return at_.replay_destructor_exception(caller, cls, at);
  }
  std::optional<QualType> replay_member_exception(sema::Sema& caller, const ast::DeclSema& decl,
                                                 EntityId function, QualType type) override {
    return at_.replay_member_exception(caller, decl, function, type);
  }
  std::optional<QualType> replay_trailing_return(sema::Sema& caller, const ast::DeclSema& tmpl,
                                                 std::span<const ast::TemplateArg> args, QualType type) override {
    return at_.replay_trailing_return(caller, tmpl, args, type);
  }
  std::optional<ast::TemplateArg> replay_lambda_value_default(sema::Sema& caller, EntityId tmpl,
                                                             const ast::TemplateParamSema& param,
                                                             const sema::Bindings& args) override {
    return at_.replay_lambda_value_default(caller, tmpl, param, args);
  }
  bool deferred_exception(EntityId f) override { return at_.deferred_exception(f); }
  bool unresolved_special_member_exception(EntityId f) override { return at_.unresolved_special_member_exception(f); }
  const sema::Classes& classes() override { return p_->classes(); }
  sema::CopyAssignment require_copy_assignment(EntityId f) override { return p_->require_copy_assignment(f); }
  std::optional<bool> defaulted_nonthrowing(EntityId f) override { return p_->defaulted_nonthrowing(f); }
  std::set<EntityId> uncertain_object_layouts() override { return at_.uncertain_object_layouts(); }
  bool peer_pure_dispatch(EntityId cls) override { return at_.peer_pure_dispatch(cls); }
  void use_typed_dynamic_cast() override { at_.use_typed_dynamic_cast(); }
  u32 presumed_line(engine::Loc at) override { return at_.presumed_line(at); }
  sema::PresumedSource presumed_source(engine::Loc at) override { return at_.presumed_source(at); }
  bool in_default_member_initializer() const override { return at_.in_default_member_initializer(); }
  std::shared_ptr<const sema::OuterBlock> local_outer_block() override { return at_.local_outer_block(); }
  void use_outer_local(engine::Loc loc) override { at_.use_outer_local(loc); }
  bool class_layout_uncertain(EntityId c) override { return at_.class_layout_uncertain(c); }
  bool explicit_specialization(EntityId c) override { return at_.explicit_specialization(c); }
  bool primary_current_instantiation(EntityId c) override { return at_.primary_current_instantiation(c); }
  const sema::ClassRec& publish_class(EntityId c, sema::ClassRec r, sema::Sema& context) override {
    return p_->publish_class(c, std::move(r), item_, context);
  }
  std::vector<DeclId> visible_decls(ast::NameId name, std::span<const EntityId> directives = {},
                                    bool immediate_call = false) override {
    return at_.visible_decls(name, directives, immediate_call);
  }
  std::vector<ast::DeclSema> qualifier_decls(ast::NameId name, std::optional<EntityId> ns,
                                            std::span<const EntityId> directives, bool type_only) override {
    return at_.qualifier_decls(name, ns, directives, type_only);
  }
  std::optional<EntityId> namespace_named(ast::NameId name, std::span<const EntityId> directives = {}) override {
    return at_.namespace_named(name, directives);
  }
  std::vector<ast::DeclSema> namespace_members(EntityId ns, ast::NameId name, bool type_only = false,
                                               bool direct_only = false, bool immediate_call = false,
                                               bool expression_lookup = false) override {
    return at_.namespace_members(ns, name, type_only, direct_only, immediate_call, expression_lookup);
  }
  std::vector<ast::DeclSema> adl_functions(EntityId ns, ast::NameId name, bool at_instantiation) override {
    return (at_instantiation || adl_at_instantiation) ? p_->adl_functions(ns, name, p_->end(), false)
                                                      : at_.adl_functions(ns, name, false);
  }
  const sema::ClassRec* adl_class(EntityId c, bool at_instantiation) override {
    // A specialization that only the instantiation's arguments name, `box<D>` for `get<0>(t)`, is
    // instantiated at the point of instantiation ([temp.point]), not where the template defines
    // the call, before its arguments may be complete.
    const bool new_specialization = p_->world().entities.rec(c).templ != EntityId::none &&
                                    !p_->classes_instantiated_.contains(std::to_underlying(c));
    if (!at_instantiation && !adl_at_instantiation && !new_specialization) return at_.adl_class(c, false);
    return is_complete(c) ? p_->classes().find(c) : nullptr;
  }
  ast::DeclSema decl_sema(DeclId d) override { return at_.decl_sema(d); }
  ast::DeclSema friend_decl(sema::Sema& caller, const ast::MemberRec& f, bool at_instantiation) override {
    return at_.friend_decl(caller, f, at_instantiation);
  }
  std::optional<ast::DeclSema> written_member(EntityId f) override { return at_.written_member(f); }
  std::optional<ast::DeclSema> visible_member_definition(EntityId f) override { return at_.visible_member_definition(f); }
  std::optional<ast::DeclSema> class_friend(EntityId f) override { return at_.class_friend(f); }
  void use_allocation_function(EntityId f, bool aligned) override { at_.use_allocation_function(f, aligned); }
  void use_library_function(EntityId f) override { at_.use_library_function(f); }
  void use_template_parameter_object(EntityId e) override { at_.use_template_parameter_object(e); }
  void use_type_info(EntityId e, QualType type_info) override { at_.use_type_info(e, type_info); }
  interp::Callee function_ir(EntityId f, bool& diagnosed_failure) override {
    return p_->function_ir(f, p_->end(), &diagnosed_failure);
  }
  sema::FunctionTypeDeduction deduced_type(EntityId f) override { return p_->deduced_type(f, p_->end()); }
  std::vector<sema::DeductionGuide> deduction_guides(EntityId t) override { return p_->deduction_guides(t, p_->end()); }
  std::optional<std::vector<ast::BaseSpec>> class_base_pattern(EntityId cls) override {
    return p_->class_base_pattern(cls);
  }
  sema::FunctionTypeDeduction generic_instance(EntityId spec, const sema::GenericClosure* known, const sema::GenericBinding&) override {
    return p_->generic_instance(spec, known, p_->end());
  }
  void generic_defined(const sema::GenericClosure& g) override { p_->generic_defs_[std::to_underlying(g.call)] = g; }
  std::optional<interp::GlobalVar> global(EntityId v) override { return p_->global(v, p_->end()); }
  bool is_constexpr(EntityId f) override { return p_->is_constexpr(f, p_->end()); }
  bool is_immediate_function(EntityId f) override { return p_->is_immediate_function(f, p_->end()); }
  bool is_complete(EntityId c) override { return p_->is_complete(c, p_->end(), true, true); }
  bool may_have_virtual_layouts() override { return p_->may_have_virtual_layouts(); }
  bool is_complete_at_source(EntityId c) override { return at_.is_complete_at_source(c); }
  std::optional<bool> defining_enum_is_scoped(EntityId e) override { return at_.defining_enum_is_scoped(e); }
  std::optional<bool> defining_enum_is_fixed(EntityId e) override { return at_.defining_enum_is_fixed(e); }
  bool require_enum_definition(EntityId e) override { return p_->require_enum_definition(e, p_->end()); }
  // A type trait whose operands were dependent where the template defines it is answered at the
  // point of instantiation, the end ([temp.point]); a concrete one keeps its definition's answer.
  std::optional<bool> type_trait_at_demand(EntityId c, engine::Loc loc) override {
    if (!at_.dependent_type_trait_operand(loc)) return std::nullopt;
    return p_->is_complete(c, p_->end(), true, true);
  }
  engine::Loc source_loc(engine::Loc loc, u32 offset) override { return at_.source_loc(loc, offset); }
  bool type_trait_instantiation_failed(EntityId e) override { return at_.type_trait_instantiation_failed(e); }
  bool variable_instantiation_failed(EntityId v) override { return p_->variable_instantiation_failed(v, p_->end()); }
  std::optional<ConstId> constant_value(EntityId v) override { return p_->constant_value(v, p_->end()); }
  bool static_reference_target(EntityId v) override { return p_->static_reference_target(v, p_->end()); }
  sema::ConstantCallEvaluation constant_call(sema::Sema& s, const sema::Ex& call) override {
    auto result = sema::Evaluator(s, *this).evaluate(call);
    return {result.value, result.reason, result.diagnosed_failure()};
  }
  // In a member's body instantiated while its class is, for a deduced return type: the members
  // declared so far.
  std::optional<ast::DeclSema> earlier_member(ast::NameId name, bool type_only, std::vector<ast::DeclSema>* functions) override {
    return instantiating_class ? at_.members_so_far(*instantiating_class, name, type_only, functions) : std::nullopt;
  }
  std::optional<ast::DeclSema> enclosing_earlier_member(EntityId cls, ast::NameId name, bool type_only,
                                                       std::vector<ast::DeclSema>* functions) override {
    return at_.enclosing_earlier_member(cls, name, type_only, functions);
  }
  std::vector<EntityId> defining_bases(EntityId c) override { return at_.defining_bases(c); }
  std::span<const sema::BaseRec> defining_base_records(EntityId c) override { return at_.defining_base_records(c); }
  std::span<const sema::BaseRec> instantiating_base_records(EntityId c) override {
    return at_.instantiating_base_records(c);
  }
  bool dependent_member_using(EntityId c, ast::NameId name) override { return at_.dependent_member_using(c, name); }
  std::optional<EntityId> instantiating_class;  // the class of the member, not complete yet
  bool instantiation_gave_up() override { return p_->instantiation_gave_up(); }
  std::optional<QualType> specialization_type(EntityId v) override { return p_->specialization_type(v, p_->end()); }
  const std::vector<sema::Expansion>* pattern_expansions() override { return p_->expansions(item_, 1); }
  std::optional<bool> satisfied(ConstId c) override { return p_->satisfied(c, p_->end()); }
  std::span<const engine::DiagnosticNote> constraint_failure(ConstId c) override { return p_->constraint_failure(c); }
  std::optional<engine::Loc> diagnostic_declaration(EntityId entity) override { return p_->diagnostic_declaration(entity); }
  std::map<std::pair<u32, u32>, ConstId>* concept_normal_forms() override { return at_.concept_normal_forms(); }
  std::optional<bool> explicit_value(ConstId c) override { return p_->explicit_value(c, p_->end()); }
  void record_nested_constraint_operand(u32 begin, u32 end) override {
    at_.record_nested_constraint_operand(begin, end);
  }
  std::optional<u32> nested_constraint_operand_end(u32 begin) override {
    return at_.nested_constraint_operand_end(begin);
  }
  bool satisfaction_failed(ConstId c) override { return p_->satisfaction_failed(c); }
  bool value_dependent_member(EntityId v) override { return p_->is_value_dependent_member(v); }
  std::optional<ast::DeclSema> template_decl(EntityId t) override { return at_.template_decl(t); }
  std::optional<ast::DeclSema> replay_function_decl(EntityId function) override {
    return at_.replay_function_decl(function);
  }
  bool use_static_member(EntityId v, bool unevaluated) override {
    return p_->use_member(v, {p_->end()}, unevaluated);
  }
  std::optional<QualType> completed_static_member_array(EntityId v) override {
    return p_->completed_static_member_array(v, p_->end());
  }
  void static_local(EntityId v, QualType t, std::optional<ConstId> value, bool usable) override {
    p_->static_locals_[std::to_underlying(v)] = {t, value, usable};
  }
  bool dependent_call(sema::u32 offset) override {
    return p_->dependent_call(item_, offset);
  }

  AtItem& pattern_context() { return at_; }
  bool adl_at_instantiation = false;

private:
  Program* p_;
  u32 item_;
  AtItem at_;  // the template's own context
};

// ---------------------------------------------------------------- item_sema

// A part's pack expansions as the records its value keeps (ast.md §6.4).
ast::SeqId<ast::ExpansionRec> expansion_list(ast::Builder& b, const std::vector<sema::Expansion>& es) {
  std::vector<ast::ExpansionRec> out;
  for (const sema::Expansion& e : es) {
    std::vector<ast::PackRefRec> packs;
    for (const sema::PackRef& r : e.packs) packs.push_back({r.depth, r.index, r.fn});
    out.push_back({e.begin, e.end, b.seq(std::span<const ast::PackRefRec>(packs))});
  }
  return b.seq(std::span<const ast::ExpansionRec>(out));
}

// [dcl.link]: the language linkage a linkage-specification's string names.
std::optional<LangLinkage> linkage_named(const pp::Region& r, u32 tok) {
  const lex::Literal& l = r.literal(r.tokens[tok]);
  std::string s;
  for (u32 u : l.units) s.push_back(static_cast<char>(u));
  if (s == "C") return LangLinkage::c;
  if (s == "C++") return LangLinkage::cxx;
  return std::nullopt;
}

// A direct base must be a complete non-union class ([class.derived], [class.union.general]).
std::optional<EntityId> complete_base_class(sema::Sema& s, QualType type, u32 at) {
  if (!s.types().is_class(type) || s.types().is_dependent(type)) {
    s.diag(at, Diag::base_not_class, type);
    return std::nullopt;
  }
  if (!s.require_complete(type, at)) return std::nullopt;
  EntityId base = s.types().class_of(type);
  if (const sema::ClassRec* r = s.classes().find(base)) {
    if (r->union_) {
      s.diag(at, Diag::base_not_class, type);
      return std::nullopt;
    }
    if (r->is_final) {
      s.diag(at, Diag::final_base, s.types().class_type(base));
      return std::nullopt;
    }
  }
  return base;
}

class ItemAnalysis {
public:
  // `inst` analyses a member item of a class template for the specialization it names, with the
  // template's arguments bound (ast.md §6.4 as amended by #88).
  ItemAnalysis(Program& p, u32 item, std::optional<Program::ClassInstantiation> inst = std::nullopt)
      : p_(&p), k_(item), it_(&p.items().items[item]), b_(p.world().ins, &p.arena_), q_(p, item, false),
        s_(p.world(), b_, q_, out_.diags, p.id(item), 0),
        ps_(p.region(), it_->begin, it_->begin + it_->decl_length(), s_), inst_(std::move(inst)) {
    ps_.set_questions(q_);
    ps_.in_typedef_linkage_class = p.typedef_linkage_class(it_->parent, /*only_member_classes=*/false);
    s_.declaration_part = true;
    if (inst_) {
      q_.at_point = inst_->point;
      q_.instantiating = inst_->spec;
    }
    // A member of a class template is in the scope of the template's head ([basic.scope.temp]).
    for (auto& head : p_->enclosing_heads(item)) s_.template_scopes.push_back(std::move(head));
    // A local class and its members see the block around it ([class.local]): its names, and the
    // arguments of a templated function's specialization (`enclosing_heads` has the parameters).
    if (auto block = p_->local_block(item, inst_ ? inst_->spec : EntityId::none)) {
      s_.template_args = block->template_args;
      s_.outer_block = std::move(block);
    }
    if (const auto local = p_->local_enums_.find(item); local != p_->local_enums_.end()) {
      s_.outer_block = local->second.block;
      s_.current_function = local->second.block->function;
      q_.at_point = p_->complete_class_point(it_->local_owner);
    }
    if (inst_) s_.template_args = inst_->args;
    // A local class in a lambda of the declaration's initializer ([class.local]).
    ps_.define_class = [this](u32 index) { return p_->define_local_class(k_, index, s_, index - it_->begin); };
    // An elaborated-type-specifier naming no class declares one in the namespace
    // ([basic.scope.pdecl]); its entity is the one its definition will have.
    ps_.qualified_hook = [this](const sema::Sema::Scope& sc) {
      if (sc.ns) {
        q_.from = p_->namespace_path(*sc.ns);
        q_.from_namespace = *sc.ns;
      } else if (sc.type && s_.types().is_class(*sc.type)) {
        q_.from_namespace = EntityId::none;
        EntityId c = s_.types().class_of(*sc.type);
        s_.current_class = c;
        q_.from = p_->namespace_path(s_.world().entities.rec(c).scope);
        // `template <class C> int W<C>::f(auto)`: the head is W's; the invented parameters make
        // the member template's own, a second one ([dcl.fct]/22, [temp.mem]/1).
        if (ps_.abbreviated && template_ && !two_heads_ && ps_.abbreviated->invented == 0 &&
            s_.world().entities.rec(c).templ != EntityId::none)
          ps_.abbreviated->open = second_head_invented_ = true;
      }
    };
    // In a member-declaration, such as in a parameter's template argument, it is the nearest
    // enclosing namespace's class too ([dcl.type.elab]/3), unless it is a member class
    // declaration `struct X;` or the class is local, whose nearest enclosing scope is a block.
    // As at namespace scope, the name is not made visible to later items (#1421).
    ps_.declare_class = [this](NameId n, Tk key, u32 at) -> std::optional<QualType> {
      const auto& items = p_->items().items;
      if (items[k_].parent != items::none && items[items[k_].parent].kind == ItemKind::class_def &&
          (ps_.is(Tk::semi) || p_->local_class_item(k_) != items::none))
        return std::nullopt;
      EntityId e = introduce_namespace_class(n);
      record_class_key(e, key, at);  // an error leaves the earlier type available for recovery
      return s_.types().class_type(e);
    };
  }

  // Analyses a member item of a class template specialization again, instantiating the
  // initializer of its static data member with declarator `ordinal` ([temp.inst]/3).
  ItemAnalysis(Program& p, u32 item, Program::ClassInstantiation inst, u32 ordinal,
               std::optional<Program::MemberDemand> layout_demand) : ItemAnalysis(p, item, std::move(inst)) {
    member_value_ = ordinal;
    member_layout_demand_ = layout_demand;
  }

  // `var` analyses a variable template's definition for the specialization it names, with the
  // template's arguments bound ([temp.inst]/7).
  ItemAnalysis(Program& p, u32 item, Program::VarInstantiation var) : ItemAnalysis(p, item) {
    var_ = std::move(var);
    q_.at_point = var_->point;
    q_.type_trait_demand = var_->point;
    s_.template_args = var_->args;
  }
  // `var` instantiates a specialization of a static data member template of class template
  // specialization `inst` ([temp.mem], [temp.inst]/7): the class's arguments and the member
  // template's are bound.
  ItemAnalysis(Program& p, u32 item, Program::ClassInstantiation inst, Program::VarInstantiation var)
      : ItemAnalysis(p, item, std::move(inst)) {
    var_ = std::move(var);
    q_.at_point = var_->point;
    q_.type_trait_demand = var_->point;
    s_.template_args = var_->args;
  }
  bool has_member_initial_value() const { return member_initial_value_; }
  bool type_trait_failure() const { return q_.observed_type_trait_failure; }
  bool class_assertion_failure() const { return q_.observed_class_assertion_failure; }
  bool variable_instantiation_failure() const { return q_.observed_variable_instantiation_failure; }

  Result<ast::ItemSema> replay_scoped_enum(EntityId e) {
    q_.replaying_scoped_enum = e;
    return run();
  }

  Result<ast::ItemSema> run() {
    try {
      analyse();
    } catch (const TooDeep&) {
      // Diagnosed: the item fails, its scopes unwound with the parse.
      tree_ = NodeId::none;
      declarators_.clear();
      bad();
    }
    return finish();
  }

  void analyse();
  void analyse_module_directive();

  // What a member of a local class cannot be: a template ([temp.mem]/2), or a friend function
  // defined in the class ([class.friend]/6). Diagnosed; the member is not declared.
  bool local_member_restricted() {
    if (p_->local_class_item(k_) == items::none) return false;
    if (it_->template_depth > 0) {
      s_.diag(0, Diag::local_class_member_template);
      bad();
      return true;
    }
    if (it_->kind == ItemKind::function)
      for (u32 j = it_->begin; j < it_->body_begin; ++j)
        if (p_->region().tokens[j].kind == Tk::kw_friend) {
          s_.diag(j - it_->begin, Diag::local_class_friend_definition);
          bad();
          return true;
        }
    return false;
  }

  // The item's record and tree, from what the analysis left.
  Result<ast::ItemSema> finish() {
    NodeId root = tree_;
    if (root == NodeId::none) {
      std::vector<ast::Child> cs;
      for (const Ex& d : declarators_) cs.push_back(sema::Sema::at(d, 0));
      root = s_.node(ast::DeclGroup{b_.list(cs)}, 0, it_->decl_length()).id;
    }
    std::vector<sema::Expansion> none;
    std::vector<u32> no_calls;
    ast::ItemSema v{root, b_.seq(std::span<const ast::DeclSema>(decls_)), expansion_list(b_, inst_ || var_ ? none : s_.expansions),
                    b_.seq(std::span<const ast::ClosureDef>(s_.closures)), asm_hidden_symbol_, asm_directive_at_,
                    b_.seq(std::span<const ast::TemplateTypeSpelling>(s_.template_type_spellings)),
                    b_.seq(std::span<const u32>(inst_ || var_ ? no_calls : s_.dependent_calls))};
    out_.value = b_.commit(v);
    s_.check_enclosing_locals(out_.value.tree, 0);
    s_.check_immediate_addresses(out_.value.tree);
    if (!s_.closures.empty()) s_.check_labels();
    for (const ast::ClosureDef& c : p_->world().ins.seqs.elements(out_.value.closures))
      s_.check_immediate_addresses(c.body, c.body_begin);
    p_->declaration_closures(out_.value.closures, k_, 0);
    if (!ps_.lambda_value_defaults().empty() && sema::no_errors(out_.diags)) {
      const auto function = std::ranges::find_if(decls_, [&](const ast::DeclSema& decl) {
        return decl.entity != EntityId::none && decl.kind == ast::DeclKind::function && (decl.flags & sema::decl_flag::template_) &&
               p_->is_namespace(p_->world().entities.rec(decl.entity).scope);
      });
      for (const auto& argument : ps_.lambda_value_defaults()) {
        if (function == decls_.end() || two_heads_)
          s_.diag(argument.tokens.first - it_->begin, Diag::not_supported, Tk::kw_template);
        else
          p_->lambda_value_defaults_.try_emplace(std::pair(function->entity, argument.index),
                                                 Program::LambdaValueDefault{k_, argument.tokens});
      }
    }
    out_.demands = std::move(s_.demands);
    return std::move(out_);
  }

private:
  // [dcl.asm]: this form takes a parenthesized constant-evaluated operand. Leave immediate
  // calls in the typed expression so evaluation can construct their result in the receiver.
  Ex namespace_asm_expression() {
    const u32 at = ps_.pos();
    ps_.bump();
    if (!ps_.expect(Tk::l_paren) || !ps_.expect(Tk::l_paren)) return {NodeId::none, at, ps_.pos()};
    ++s_.immediate_context;
    Ex operand = ps_.expression();
    --s_.immediate_context;
    if (!ps_.expect(Tk::r_paren) || !ps_.expect(Tk::r_paren) || !ps_.expect(Tk::semi))
      return {NodeId::none, at, ps_.pos()};
    if (!ps_.at_end()) {
      s_.diag(ps_.pos(), Diag::unexpected_token, ps_.kind());
      return {NodeId::none, at, ps_.pos()};
    }
    return operand;
  }

  static std::optional<std::string_view> hidden_asm_symbol(std::string_view bytes) {
    if (!bytes.starts_with(".hidden")) return std::nullopt;
    bytes.remove_prefix(std::string_view(".hidden").size());
    const auto first = bytes.find_first_not_of(" \t");
    if (first == 0 || first == std::string_view::npos) return std::nullopt;
    bytes.remove_prefix(first);
    if (bytes.ends_with('\n')) bytes.remove_suffix(1);
    auto start = [](char ch) {
      return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || ch == '_' || ch == '.' || ch == '$';
    };
    if (bytes.empty() || !start(bytes.front())) return std::nullopt;
    if (!std::ranges::all_of(bytes.substr(1), [&](char ch) { return start(ch) || (ch >= '0' && ch <= '9'); }))
      return std::nullopt;
    return bytes;
  }

  // The language linkage of the enclosing linkage-specifications ([dcl.link]): the innermost.
  std::optional<LangLinkage> enclosing_linkage() {
    for (u32 j = it_->parent; j != items::none; j = p_->items().items[j].parent) {
      const items::Item& outer = p_->items().items[j];
      if (outer.kind == ItemKind::linkage_block)
        if (auto l = linkage_named(p_->region(), outer.declaration_begin() + 1)) return *l;
    }
    return std::nullopt;
  }

  // A simple-declaration or the declaration part of a function-definition ([dcl.pre],
  // [dcl.fct.def.general]), possibly after `extern "C"` ([dcl.link]).
  void declaration();

  // One using-declarator, the `declarator`th, of a member using-declaration of class `ce` (its
  // declaration `c`) ([namespace.udecl]/3): it names a member of a base class. A member function
  // or a set of them, a data member or an enumerator become members of `ce` for lookup
  // (`Program::introduce_members`); a member type is declared as a member alias would be
  // ([temp.res.general]/4, #1425). A base that is dependent is named again in each
  // specialization's analysis of the item ([temp.dep.type]).
  bool member_using_declarator(const ast::DeclSema& c, EntityId ce, u32 declarator);

  // One using-declarator at namespace scope: `N::x` or `::x` ([namespace.udecl]).
  bool using_declarator();

  // Whether two declarations of one name in one scope conflict ([basic.scope.scope]/4): not the
  // same entity, not two names of one type (typedef-names, classes, enumerations: [dcl.typedef]/5),
  // not both functions (overloads), and not a class or enumeration and a variable or function,
  // which hides it.
  bool conflict(const ast::DeclSema& a, const ast::DeclSema& b) {
    using K = ast::DeclKind;
    auto type = [](K k) { return k == K::class_ || k == K::enum_; };
    auto names_type = [&](K k) { return type(k) || k == K::type_alias; };
    auto object = [](K k) { return k == K::variable || k == K::function; };
    if (a.entity == b.entity || (a.kind == K::function && b.kind == K::function)) return false;
    if (names_type(a.kind) && names_type(b.kind)) return s_.types().canonical(a.type) != s_.types().canonical(b.type);
    return !((type(a.kind) && object(b.kind)) || (object(a.kind) && type(b.kind)));
  }
  // Whether a declaration `d` of `n` here conflicts with what an earlier using-declaration of this
  // scope introduced ([namespace.udecl]/10).
  bool clashes_with_using(NameId n, u32 at, ast::DeclKind kind, QualType type = {}) {
    ast::DeclSema d{};
    d.kind = kind;
    d.type = type;
    d.entity = EntityId::none;
    for (DeclId u : p_->used_in(p_->world().ins.names.spelling(n), p_->ns_of(k_), k_))
      if (auto t = p_->decl_sema(u); t && conflict(d, *t)) {
        s_.diag(at, Diag::conflicting_declaration, n);
        return true;
      }
    return false;
  }

  // A member operator function ([over.oper.general]/7–10, [over.unary], [over.binary],
  // [over.assign]): not static except `()` and `[]` ([over.call], [over.sub]), and with the
  // operator's arity less the object.
  // An explicit object parameter counts as the object ([over.oper.general]/7).
  bool member_operator_ok(const parse::Declarator& d, bool is_static, bool explicit_object = false) {
    const std::size_t written = d.params.size() - (explicit_object ? 1 : 0);
    std::string_view n = p_->world().ins.names.spelling(d.name);
    if (n == lex::conversion_function_name) {
      if (is_static) s_.diag(d.name_at, Diag::conversion_static);
      else if (written != 0 || d.variadic) s_.diag(d.name_at, Diag::conversion_parameters);
      else return true;
      return false;
    }
    if (!n.starts_with("operator") || n.size() == 8) return true;
    std::string_view op = n.substr(8);
    // [class.free]: the allocation functions are static, checked by `member_allocation_ok`.
    if (op == "()" || op == "[]" || sema::is_allocation_name(n)) return true;
    if (is_static) {
      s_.diag(d.name_at, Diag::operator_static, d.name);
      return false;
    }
    std::size_t count = written;
    bool ok = op == "->"                                  ? count == 0
              : op == "~" || op == "!" || op == " co_await" ? count == 0
              : op == "+" || op == "-" || op == "*" || op == "&" || op == "++" || op == "--" ? count <= 1
                                                                                             : count == 1;
    if (!ok) s_.diag(d.name_at, Diag::operator_arity, d.name);
    return ok;
  }

  // A non-member operator function ([over.oper.general]/7–10): a parameter of class or enumeration
  // type (or a reference to one), one or two of them, and not `=`, `()`, `[]` or `->`, which only
  // a member may be.
  // A redeclaration of function `f` ([dcl.fct.default]/4): it inherits the default arguments of
  // the earlier declarations `prior` found, may not give one again, and, with them, every parameter
  // after one with a default argument has one.
  bool merge_defaults(std::vector<ast::ParamSema>& params, std::span<const ast::DeclSema> prior, EntityId f,
                      const parse::Declarator& d);
  // [dcl.fct.default]/4: after a parameter with a default argument, each has one, but for a pack.
  bool defaults_trail(std::span<const ast::ParamSema> params, std::span<const parse::Param> written, u32 name_at) {
    bool seen = false;
    for (std::size_t i = 0; i < params.size(); ++i) {
      if (params[i].default_arg != NodeId::none || (i < written.size() && written[i].default_tokens)) seen = true;
      else if (seen && !(params[i].flags & sema::param_flag::pack_element) &&
               s_.types().kind(params[i].type) != sema::TypeKind::pack_expansion) {
        s_.diag(i < written.size() ? written[i].at : name_at, Diag::default_arg_missing);
        return false;
      }
    }
    return true;
  }
  // Default arguments are allowed only in a function declaration's own parameters
  // ([dcl.fct.default]/3), and of operator functions only for `operator()` and `operator[]`
  // ([over.oper.general]/10).
  bool defaults_allowed(std::span<const parse::Param> written, bool function, NameId name) {
    auto d = std::ranges::find_if(written, [](const parse::Param& p) { return p.default_arg != NodeId::none || p.default_tokens.has_value(); });
    if (d == written.end()) return true;
    std::string_view n = p_->world().ins.names.spelling(name);
    bool op = n.starts_with("operator") && n.size() > 8 && !std::isalnum(static_cast<unsigned char>(n[8])) && n[8] != '_';
    if (function && (!op || n == "operator()" || n == "operator[]")) return true;
    s_.diag(d->at, Diag::default_arg_not_allowed);
    return false;
  }

  bool operator_function_ok(const parse::Declarator& d) {
    std::string_view n = p_->world().ins.names.spelling(d.name);
    if (!n.starts_with("operator") || n.size() == 8 || n.starts_with(lex::literal_operator_prefix)) return true;
    std::string_view op = n.substr(8);
    if (sema::is_allocation_name(n)) return true;  // checked by allocation_declaration_ok
    sema::Types& types = s_.types();
    if (op == "=" || op == "()" || op == "[]" || op == "->") {
      s_.diag(d.name_at, Diag::operator_member_only, d.name);
      return false;
    }
    std::size_t count = d.params.size();
    bool unary_only = op == "~" || op == "!" || op == " co_await", binary_only = !(unary_only || op == "+" || op == "-" || op == "*" || op == "&" ||
                                                              op == "++" || op == "--");
    if (count == 0 || count > 2 || (unary_only && count != 1) || (binary_only && count != 2) || types.rec(d.type).variadic) {
      s_.diag(d.name_at, Diag::operator_arity, d.name);
      return false;
    }
    // [over.inc]/1: the second parameter of a postfix form has type `int`.
    if ((op == "++" || op == "--") && count == 2 && !types.is_dependent(d.params[1].type) &&
        types.canonical(sema::Types::unqualified(d.params[1].type)) != types.builtin(sema::Builtin::int_)) {
      s_.diag(d.params[1].at, Diag::operator_postfix_parameter, d.name);
      return false;
    }
    if (!std::ranges::any_of(d.params, [&](const parse::Param& p) {
          QualType t = types.referee(p.type);
          return types.is_class(t) || types.is_enum(t) || types.is_dependent(t);
        })) {
      s_.diag(d.name_at, Diag::operator_needs_class, d.name);
      return false;
    }
    return true;
  }

  bool literal_operator_named(NameId n) { return p_->world().ins.names.spelling(n).starts_with(lex::literal_operator_prefix); }

  bool literal_operator_ok(const DeclSpec& spec, const parse::Declarator& d, LangLinkage lang, bool templ) {
    sema::Types& types = s_.types();
    if (spec.is_typedef || !types.is_function(d.type) || (d.qualified && !d.scope.ns)) {
      s_.diag(d.name_at, Diag::literal_operator_scope);
      return false;
    }
    if (lang == LangLinkage::c) {
      s_.diag(d.name_at, Diag::literal_operator_linkage);
      return false;
    }
    if (templ) {
      auto f = types.rec(d.type);
      const auto& head = s_.template_scopes.back();
      bool string_template = head.size() == 1 && head[0].kind == ast::TemplateArgKind::value && !head[0].pack &&
                             types.is_class(head[0].type);
      if (!f.variadic && f.params.empty() && (s_.numeric_literal_template(head) || string_template)) return true;
    } else if (s_.literal_operator_form(d.type) != sema::Sema::LiteralOperatorForm::invalid) {
      return true;
    }
    s_.diag(d.name_at, Diag::literal_operator_parameters);
    return false;
  }

  // A typedef-name or alias-declaration at namespace scope ([dcl.typedef]). In its scope it may
  // only redeclare a typedef-name, class or enumeration as the type it already is (/5, /6).
  bool declare_alias(NameId name, u32 at, QualType type);
  void conflicting_type(Diag kind, u32 at, NameId name, const ast::DeclSema& earlier, QualType written);

  struct EnumValue {
    ast::Bits128 bits{};
    bool negative = false;
  };

  // An unsigned 128-bit value can have its high bit set while remaining positive.
  bool holds(QualType t, EnumValue value) {
    const auto builtin = *s_.types().builtin_of(t);
    const auto shape = builtin == sema::Builtin::bool_ ? sema::IntShape{1, false}
                                                       : sema::shape(s_.world().target, builtin);
    if ((value.negative && !shape.is_signed) || (!value.negative && shape.is_signed && ast::is_negative(value.bits)))
      return false;
    return ast::wrap(value.bits, shape.bits, shape.is_signed) == value.bits;
  }

  u32 after_definition_attributes() {
    const u32 back = it_->begin + ps_.pos();
    ps_.seek(it_->brace_end);
    ps_.skip_attributes(nullptr, 0, nullptr, false, Parser::attr_gnu);
    const u32 after = it_->begin + ps_.pos();
    ps_.seek(back);
    return after;
  }

  bool supported_definition_attributes(u32 after, std::span<const std::pair<u32, u32>> applied = {}) {
    if (!layout_attribute(p_->region(), it_->brace_end, after, LayoutAttributes::trailing_definition, applied))
      return true;
    s_.diag(it_->brace_end - it_->begin, Diag::post_definition_layout_attribute);
    return false;
  }

  // The first declarator with the same type as the unnamed class or enum ([dcl.typedef]).
  std::optional<std::pair<NameId, u32>> typedef_name_after_braces() {
    const u32 token = it_->typedef_linkage_name;
    if (token == items::none) return std::nullopt;
    return std::pair(ps_.name_of(p_->region().tokens[token]), token - it_->begin);
  }

  // Whether a typedef-name of this scope names `n` as another type than `t`, which a class or
  // enumeration named `n` would clash with ([basic.scope.scope]/4, [dcl.typedef]/6).
  // With no type (a class template's name), any typedef-name of that name clashes ([temp.pre]/7).
  bool alias_clash(NameId n, std::optional<QualType> t) {
    for (DeclId p : q_.visible_decls(n))
      if (auto ds = p_->decl_sema(p); ds && ds->kind == ast::DeclKind::type_alias && same_scope(*ds) &&
                                      (!t || s_.types().canonical(ds->type) != s_.types().canonical(*t)))
        return true;
    return false;
  }

  // The entity of the namespace-scope class named `n` (§4.3: scope, name).
  EntityId class_entity(NameId n) {
    return s_.world().entities.entity({sema::EntityKind::class_, n, {}, LangLinkage::cxx, ast::Linkage::external, {}, ns_entity()});
  }
  // The namespace this item is a member of ([basic.namespace]).
  EntityId ns_entity() { return p_->namespace_entity(p_->ns_of(k_)); }
  // Whether an earlier declaration found by lookup is in this item's own scope, the only one a
  // declaration here can redeclare or clash with.
  bool same_scope(const ast::DeclSema& d) {
    const sema::Entities& entities = s_.world().entities;
    if (d.anonymous_union_object != EntityId::none) return entities.rec(d.anonymous_union_object).scope == ns_entity();
    EntityId scope = entities.rec(d.entity).scope;
    // The entity lives in the enumeration, but an unscoped enumerator also binds its name in
    // the enumeration's enclosing scope ([dcl.enum]/12).
    if (d.kind == ast::DeclKind::enumerator) scope = entities.rec(scope).scope;
    return scope == ns_entity();
  }
  bool same_function_parameters(QualType a, QualType b, bool compare_ref = true, bool compare_cv = true) {
    const auto& types = s_.types();
    const auto& interner = s_.world().ins.types;
    const auto first = interner.get<ast::TFunction>(types.canonical(a));
    const auto second = interner.get<ast::TFunction>(types.canonical(b));
    return first.params == second.params && first.variadic == second.variadic && (!compare_cv || first.cv == second.cv) &&
           (!compare_ref || first.ref == second.ref);
  }
  // The arguments of a partial specialization of `tmpl` ([temp.spec.partial]), given as `args`:
  // completed, and checked against [temp.spec.partial]/9; none, diagnosed, if they break it.
  std::optional<std::vector<ast::TemplateArg>> partial_arguments(const ast::DeclSema& tmpl, std::span<const ast::TemplateArg> args,
                                                                 u32 at);
  // `X<args>` after `template<…> class-key X`: the specialization of the partial specialization's
  // parameters it is the pattern of; none, diagnosed, if X is no class template.
  std::optional<EntityId> partial_class(NameId name, u32 name_at) {
    const EntityId owner = p_->in_class(k_) ? s_.current_class : EntityId::none;
    auto tmpl = owner == EntityId::none ? s_.class_template(name) : s_.type_template(name);
    if (!tmpl || tmpl->kind != ast::DeclKind::class_ ||
        (owner != EntityId::none && s_.world().entities.rec(tmpl->entity).scope != owner)) {
      s_.diag(name_at, Diag::not_a_template, name);
      return std::nullopt;
    }
    std::optional<u32> replay_at;
    auto args = ps_.template_argument_list(&replay_at);
    if (!args) return std::nullopt;
    auto full = partial_arguments(*tmpl, *args, name_at);
    if (!full) return std::nullopt;
    if (replay_at) p_->partial_replays_.emplace(k_, Program::PartialReplay{*replay_at, *tmpl, s_.dependent_calls});
    return s_.class_specialization(tmpl->entity, *full, partial_constraints_ == ConstId::none ? sema::Fp128{} : partial_constraints_fp_);
  }
  // `template<…> class-key X<args> { … }`: a partial specialization of class template X
  // ([temp.spec.partial]). Its members are analysed as those of `X<args>`, the specialization of
  // its own parameters it is the pattern of, as a class template's are as its current
  // instantiation's.
  void partial_class_definition(Tk key, NameId name, u32 name_at);
  // `template<…> T v<args> …`: a partial specialization of variable template v
  // ([temp.spec.partial]), whose declaration is the pattern of the specializations it matches.
  bool partial_variable(const parse::Declarator& d, ast::DeclSema& sem, u16 flags, bool fn) {
    auto tmpl = fn ? std::nullopt : s_.variable_template(d.name);
    if (!tmpl) {
      s_.diag(d.name_at, Diag::not_a_template, d.name);  // functions have no partial specializations
      return false;
    }
    auto full = partial_arguments(*tmpl, *d.template_args, d.template_args_at);
    if (!full) return false;
    sem.entity = s_.variable_specialization(tmpl->entity, *full,
                                            partial_constraints_ == ConstId::none ? sema::Fp128{} : partial_constraints_fp_);
    sem.flags = u16(flags | sema::decl_flag::template_ | sema::decl_flag::partial);
    sem.params = b_.seq(std::span<const ast::ParamSema>{});
    sem.template_params = b_.seq(std::span<const ast::TemplateParamSema>(s_.template_scopes.back()));
    sem.constraints = partial_constraints_;
    if (auto prior = p_->declaration(sem.entity, k_); prior && (prior->flags & sema::decl_flag::definition)) {
      s_.diag(d.name_at, Diag::redefinition, d.name);
      return false;
    }
    if (d.replay_template_args_at)
      p_->partial_replays_.emplace(k_, Program::PartialReplay{*d.replay_template_args_at, *tmpl, s_.dependent_calls});
    return true;
  }

  // The base-clause of an explicit or partial specialization `self` of class template `name`
  // ([class.derived.general]): a union has none ([class.union.general]/1).
  bool specialization_base_clause(Tk key, NameId name, EntityId self, std::vector<sema::BaseRec>& bases,
                                  std::vector<Program::ClassBasePattern>& pattern) {
    if (key == Tk::kw_union) {
      s_.diag(ps_.pos(), Diag::union_with_base);
      return false;
    }
    return base_clause(key, name, bases, pattern, self);
  }
  // `X<args>` after `template<> class-key X` ([temp.expl.spec]/1): the specialization of class
  // template X it declares; none, diagnosed, if X is no class template. With `ns`, X is named
  // `ns::X`: a member of that namespace, which the declaration's namespace encloses
  // ([temp.expl.spec]/2, [dcl.meaning.general]/2.3).
  std::optional<EntityId> explicit_class(NameId name, u32 name_at, std::optional<EntityId> ns = std::nullopt) {
    auto tmpl = ns ? s_.namespace_class_template(*ns, name) : s_.class_template(name);
    if (!tmpl) {
      s_.diag(name_at, Diag::not_a_template, name);
      return std::nullopt;
    }
    if (ns && !Program::encloses(p_->ns_of(k_), p_->namespace_path(*ns))) {
      s_.diag(name_at, Diag::specialization_namespace, name);
      return std::nullopt;
    }
    if (!ps_.is(Tk::less)) {
      s_.diag(name_at, Diag::specialization_needs_arguments, name);
      return std::nullopt;
    }
    auto args = ps_.template_argument_list();
    if (!args) return std::nullopt;
    auto t = s_.class_template_id(*tmpl, *args, name_at, ps_.pos());
    if (!t) return std::nullopt;
    p_->specialization_named_at(s_.types().class_of(*t), name_at);
    return s_.types().class_of(*t);
  }
  // `template<> class-key X<args> { … }`: the definition of a class template specialization
  // ([temp.expl.spec]), a class like any other, whose entity is the specialization's.
  void explicit_class_definition(Tk key, NameId name, u32 name_at, std::optional<EntityId> ns = std::nullopt);

  // An alias template ([temp.alias]): its entity is (scope, name, head); a use of it is the type it
  // stands for with the arguments substituted (`Sema::class_template_id`). It is the only
  // declaration of its name in the namespace ([temp.alias]/1, [basic.scope.scope]).
  bool alias_template(NameId name, u32 at, QualType type);
  // A deduction-guide at namespace scope ([temp.deduct.guide]): `explicit-specifier(opt)
  // template-name ( parameter-declaration-clause ) -> simple-template-id ;`, after a template-head
  // and before a requires-clause if it is a template. It declares no name; class template argument
  // deduction reads it (`Program::deduction_guides`).
  void deduction_guide();
  // An explicit instantiation ([temp.explicit]) of a function template specialization or of a
  // member function of a class template specialization: `extern template R f<A>(A);` declares it,
  // `template R f<A>(A);` defines it. It declares no name; `Program::instance` reads it.
  void explicit_instantiation();
  void explicit_class_instantiation(const DeclSpec& spec, u32 at, bool definition);
  void explicit_variable_instantiation(const parse::Declarator& declaration, u32 at, bool definition);
  // A lambda in a constraint's definition belongs to no declaration; its closure type there is a
  // pattern, and each satisfaction has its own (`AtomAnalysis`).
  sema::Sema::ClosureOwner constraint_owner() {
    const EntityId around = s_.current_class != EntityId::none ? s_.current_class : ns_entity();
    return {around, ast::Linkage::internal, ast::mix(ast::seed("ycxx.parse.constraint-closure"), s_.world().ins.items.fp(p_->id(k_)))};
  }
  // A template-head's requires-clause ([temp.pre]/9), after it: its normal form, and its tokens'
  // fingerprint for the declaration's identity.
  void head_requires_clause() {
    if (!ps_.is(Tk::kw_requires)) return;
    ps_.bump();
    u32 begin = ps_.pos();
    const sema::Sema::ClosureOwnerScope owner(s_, constraint_owner());
    head_requires_ = ps_.constraint_expression(true, &head_constraint_.expression);
    head_constraint_.tokens = ps_.clause_fp(begin, ps_.pos());
    constraints_fp_ = ast::mix(constraints_fp_, head_constraint_.tokens);
  }
  // A declarator's trailing requires-clause ([dcl.decl]/4).
  void trailing_requires_clause(std::span<const parse::Param> params) {
    if (!ps_.is(Tk::kw_requires)) return;
    ps_.bump();
    u32 begin = ps_.pos();
    const sema::Sema::ClosureOwnerScope owner(s_, constraint_owner());
    trailing_requires_ = ps_.trailing_function_constraint(params, trailing_constraint_.expression);
    trailing_constraint_.tokens = ps_.clause_fp(begin, ps_.pos());
    constraints_fp_ = ast::mix(ast::mix(constraints_fp_, u64(1)), trailing_constraint_.tokens);
  }
  // A member-declarator's trailing requires-clause ([class.mem.general]), with the function's
  // parameters in scope ([basic.scope.param]). Only a templated function has one
  // ([dcl.decl.general]/4). A non-template member of a class template specialization reads it as
  // its pattern does and keeps it with the specialization's arguments, unsubstituted
  // (`ast::VBoundConstraint`): nothing in it is substituted or checked before the member is used
  // ([temp.inst]/17), and a mapping that cannot be formed then leaves it unsatisfied
  // ([temp.constr.atomic]/3).
  // Each member-declarator has its own ([class.mem.general]). A non-templated function's is
  // diagnosed, then read and dropped, so the member is still declared.
  // `object`: the type of `this` in it, for a non-static member function ([expr.prim.this]/2).
  // `defer_layout`: in a class template's definition, its class's layout is not known yet.
  bool member_requires_clause(const std::vector<parse::Param>& params, std::optional<QualType> object = std::nullopt,
                              bool defer_layout = false);
  // `c` with each atom spelled in class `from` looked up in class `to` instead.
  ConstId atoms_looked_up_in(ConstId c, EntityId from, EntityId to);
  // The identity a non-template member's trailing requires-clause gives it ([basic.scope.scope]/4):
  // its own tokens, never a template-head's; none without one.
  sema::Fp128 member_constraints_fp() const {
    return trailing_requires_ == ConstId::none ? sema::Fp128{}
                                               : ast::mix(ast::mix(sema::Fp128{}, u64(1)), trailing_constraint_.tokens);
  }
  // A partial specialization's associated constraints ([temp.constr.decl]/3: its head's
  // type-constraints, then its requires-clause) and, into `fp`, their tokens' fingerprint, as
  // `associated_constraints` gives them, without mixing into `constraints_fp_`.
  ConstId partial_constraints(sema::Fp128& fp) {
    sema::Templates t = s_.templates();
    ConstId c = ConstId::none;
    fp = constraints_fp_;
    for (ConstId tc : s_.head_constraints) {
      c = t.constraint_op(0, c, tc);
      fp = ast::mix(fp, s_.world().ins.values.fp(tc));
    }
    return t.constraint_op(0, c, head_requires_);
  }
  // The declaration's associated constraints ([temp.constr.decl]/3): its head's type-constraints
  // in order, its head's requires-clause, its trailing requires-clause; with their fingerprint.
  ConstId associated_constraints() {
    sema::Templates t = s_.templates();
    ConstId c = ConstId::none;
    associated_ = true;
    for (ConstId tc : s_.head_constraints) {
      c = t.constraint_op(0, c, tc);
      constraints_fp_ = ast::mix(constraints_fp_, s_.world().ins.values.fp(tc));
    }
    c = t.constraint_op(0, c, head_requires_);
    for (ConstId tc : abbreviated_constraints_) {
      c = t.constraint_op(0, c, tc);
      constraints_fp_ = ast::mix(constraints_fp_, s_.world().ins.values.fp(tc));
    }
    return t.constraint_op(0, c, trailing_requires_);
  }
  // The fingerprint `associated_constraints` leaves in `constraints_fp_`, also before it runs:
  // a member template's identity, with its head's and its invented parameters' type-constraints,
  // which a redeclaration or an out-of-class definition is compared by ([temp.over.link]/6).
  sema::Fp128 associated_constraints_fp() {
    sema::Fp128 fp = constraints_fp_;
    if (associated_) return fp;
    for (ConstId tc : s_.head_constraints) fp = ast::mix(fp, s_.world().ins.values.fp(tc));
    for (ConstId tc : abbreviated_constraints_) fp = ast::mix(fp, s_.world().ins.values.fp(tc));
    return fp;
  }
  // `template<…> concept C = constraint-expression;` ([temp.concept]): C's normal form is its
  // constraint-expression's. A concept has no associated constraints of its own, and its name
  // is the only one of its kind in its scope ([temp.concept]/4, /5).
  void concept_definition();
  // Whether a template-head's pack, if any, is its last parameter ([temp.param]).
  static bool pack_last(std::span<const ast::TemplateParamSema> head) {
    for (std::size_t i = 0; i + 1 < head.size(); ++i)
      if (head[i].pack) return false;
    return true;
  }
  // A class template's definition ([temp.class]): the template's entity, (scope, name, head), and
  // as its type the current instantiation `X<T…>` ([temp.dep.type]), whose class its members are.
  // A member class template's scope is its class `owner` ([temp.mem]/1).
  ast::DeclSema class_template_decl(NameId name, bool definition = true, EntityId owner = EntityId::none);
  // A member class template's definition in its class ([temp.mem]/1): declared as the class's
  // member, its members analysed as the current instantiation's.
  void member_class_template_definition(Tk key, NameId name, u32 name_at, EntityId owner, bool is_final,
                                        std::vector<sema::BaseRec>& bases, std::function_ref<bool()> read_bases);

  ast::DeclSema class_decl(EntityId e, bool definition) {
    ast::DeclSema sem{};
    sem.entity = e;
    sem.type = s_.types().class_type(e);
    sem.kind = ast::DeclKind::class_;
    sem.linkage = ast::Linkage::external;
    sem.storage = ast::Storage::none;
    sem.access = ast::Access::none;
    sem.flags = definition ? sema::decl_flag::definition : 0;
    sem.attributes = b_.seq(std::span<const NodeId>{});
    sem.constraint = NodeId::none;
    sem.constraints = ast::ConstId::none;
    sem.contracts = NodeId::none;
    sem.params = b_.seq(std::span<const ast::ParamSema>{});
    sem.template_params = b_.seq(std::span<const ast::TemplateParamSema>{});
    return sem;
  }

  bool record_class_key(EntityId c, Tk key, u32 at) {
    bool is_union = key == Tk::kw_union;
    auto previous = sema::Templates(s_.world(), p_->classes_).is_union_class(c);
    if (previous && *previous != is_union) {
      s_.diag(at, Diag::conflicting_declaration, s_.world().entities.rec(c).name);
      return false;
    }
    p_->classes_.record_class_key(c, is_union);
    return true;
  }

  bool class_declared(const ast::DeclSema& sem, Tk key, u32 at) {
    if (!record_class_key(sem.entity, key, at)) return false;
    if (sem.flags & sema::decl_flag::definition) p_->class_definition_keys_.emplace(k_, key);
    decls_.push_back(sem);
    p_->declared(sem, k_, inst_.has_value());
    return true;
  }

  bool class_head_alignment_ahead() const {
    return Parser::is_class_key(ps_.kind()) && ps_.kind(ps_.past_attributes(1)) == Tk::kw_alignas;
  }

  // `'x' is not supported yet` for the region's token `at`: a keyword or punctuator by its
  // spelling, an identifier by its name.
  void unsupported_token(u32 at) {
    const lex::Tok& t = p_->region().tokens[at];
    if (t.kind == Tk::identifier) s_.diag(at - it_->begin, Diag::not_supported_name, ps_.name_of(t));
    else s_.diag(at - it_->begin, Diag::not_supported, t.kind);
  }

  void unsupported_class_alignment() {
    s_.diag(ps_.pos() + ps_.past_attributes(1), Diag::not_supported, Tk::kw_alignas);
    bad();
  }

  // [dcl.align]: evaluate every specifier, even when another is stricter.
  std::optional<Program::ClassAlignment> read_alignment(std::vector<ast::AnnotationSema>& annotations, bool field = false,
                                                        bool templated = false);

  // [dcl.type.elab]: the attribute sequence is allowed on a standalone class declaration.
  void aligned_class_declaration();

  // GNU `__attribute__((aligned(N)))` alone after a class definition's closing brace. False after
  // a diagnostic; `out` stays empty for any other attributes there.
  bool trailing_gnu_alignment(std::optional<Program::ClassAlignment>& out);

  bool check_class_alignment_redeclaration(u32 cls, const Program::ClassAlignment& alignment);

  // A class definition at namespace scope ([class.pre]): `class-key identifier { … }`, then
  // its declarators. The member-specification is the members' items (§4.2); `class_def` reads
  // them. In an ordinary class it defines a nested class ([class.nest]), whose declarators are
  // members of the enclosing class.
  void class_definition();

  // The entity of the class named `n` that is a member of class `owner` ([class.nest]).
  EntityId nested_class_entity(NameId n, EntityId owner) {
    return s_.world().entities.entity({.kind = sema::EntityKind::class_, .name = n, .scope = owner});
  }

  // [class.access.general]: a member class keeps the access of its first declaration.
  bool set_member_class_access(ast::DeclSema& sem, NameId name, u32 name_at) {
    const auto key = p_->class_definition_keys_.find(it_->parent);
    sem.access = key != p_->class_definition_keys_.end() && key->second == Tk::kw_class
                     ? ast::Access::private_ : ast::Access::public_;
    for (u32 member : p_->items().items[it_->parent].members) {
      if (member == k_) break;
      const auto& item = p_->items().items[member];
      if (item.kind != ItemKind::access_spec) continue;
      const Tk label = p_->region().tokens[item.begin].kind;
      sem.access = label == Tk::kw_public ? ast::Access::public_ :
                   label == Tk::kw_protected ? ast::Access::protected_ : ast::Access::private_;
    }
    if (auto previous = q_.earlier_member(name, /*type_only=*/true);
        previous && (previous->entity != sem.entity || previous->access != sem.access)) {
      s_.diag(name_at, Diag::conflicting_declaration, name);
      return false;
    }
    return true;
  }

  // `class-key attribute-specifier-seq(opt) identifier ;` in class `owner`: it declares a member
  // class, or redeclares one an earlier member declared ([class.nest], [dcl.type.elab]/3).
  // `template<…> class-key identifier ;` in class `owner`: a member class template declared
  // before its definition ([temp.mem]/1). The definition later in the class declares the same
  // template, as `template<bool C> class iterator;` in libycxx's views does.
  void member_class_template_declaration(EntityId owner) {
    const Tk key = ps_.kind();
    ps_.bump();
    ps_.skip_attributes(nullptr, Parser::attr_std | Parser::attr_gnu);
    const NameId name = ps_.name_of(ps_.tok());
    const u32 name_at = ps_.pos();
    ps_.bump();
    if (name == s_.world().entities.rec(owner).name) {  // [class.mem.general]
      s_.diag(name_at, Diag::member_named_as_class, name);
      return bad();
    }
    ast::DeclSema sem = class_template_decl(name, /*definition=*/false, owner);
    if (const auto prior = q_.earlier_member(name);
        prior && !(prior->kind == ast::DeclKind::class_ && (prior->flags & sema::decl_flag::template_) &&
                   prior->entity == sem.entity)) {
      s_.diag(name_at, Diag::conflicting_declaration, name);
      return bad();
    }
    if (!set_member_class_access(sem, name, name_at) || !record_class_key(sem.entity, key, name_at) ||
        !class_declared(sem, key, name_at))
      return bad();
    s_.own.push_back({name, sem});
    if (!ps_.expect(Tk::semi)) bad();
  }

  void member_class_declaration(EntityId owner) {
    const Tk key = ps_.kind();
    ps_.bump();
    std::vector<ast::AnnotationSema> annotations;
    ps_.skip_attributes(nullptr, Parser::attr_std | Parser::attr_gnu, &annotations);
    const NameId name = ps_.name_of(ps_.tok());
    const u32 name_at = ps_.pos();
    ps_.bump();
    const EntityId entity = nested_class_entity(name, owner);
    if (s_.declared_template_param(name)) {
      s_.diag(name_at, Diag::redeclared_local, name);
      return bad();
    }
    if (s_.world().entities.rec(owner).has_class_tag(name)) {  // [class.mem.general]
      s_.diag(name_at, Diag::member_named_as_class, name);
      return bad();
    }
    ast::DeclSema sem = class_decl(entity, false);
    if (!set_member_class_access(sem, name, name_at)) return bad();
    sem.annotations = b_.seq(std::span<const ast::AnnotationSema>(annotations));
    if (!class_declared(sem, key, name_at)) return bad();
    s_.own.push_back({name, sem});
    if (!ps_.expect(Tk::semi)) bad();
  }

  // The class a qualified class-head-name `O::I` names the member of ([class.pre]/3), with `name`
  // and `name_at` set to I's; none, diagnosed, unless O is a complete ordinary class that has
  // declared a member class I and this namespace encloses O.
  EntityId member_class_qualifier(NameId& name, u32& name_at);

  // A member class's definition: in its class (`owner`, [class.nest]), or, with `owner` none,
  // after a qualified class-head-name at namespace scope ([class.pre]/3). The declarators after
  // its braces are members of `owner`, or namespace-scope declarations. `read_bases` reads its
  // base-clause into `bases` once its name is declared.
  void member_class_definition(Tk key, NameId name, u32 name_at, EntityId entity, EntityId owner, bool is_final,
                               std::vector<sema::BaseRec>& bases, std::function_ref<bool()> read_bases,
                               std::vector<ast::AnnotationSema>& annotations,
                               std::vector<ast::AnnotationSema>& leading_annotations, u32 at, bool td);

  // An unnamed nested class or union with a declarator (or an anonymous union) in a class
  // ([class.pre], [class.mem.general], [class.union.anon]). The head occupies declaration slot 0,
  // and the declarators that follow it belong to the enclosing class.
  void unnamed_nested_class_member();
  // The unnamed data member an anonymous union `head` declares in class `owner` ([class.union.anon]).
  void anonymous_union_member(const ast::DeclSema& head, EntityId owner);
  void namespace_anonymous_union();

  // A base-clause ([class.derived.general]): `: [virtual] [access] class-name, …`. Each base is a
  // complete class other than this one, named once ([class.mi]/3); its access defaults to
  // private for a `class`, public for a `struct` ([class.access.base]/2). `self` is the class
  // being defined when it is a specialization, whose other specializations may be bases.
  bool base_clause(Tk key, NameId name, std::vector<sema::BaseRec>& bases,
                   std::vector<Program::ClassBasePattern>& pattern, EntityId self = EntityId::none,
                   bool replay = false);

  // [dcl.enum]: an opaque declaration or a definition of an enumeration in this namespace.
  bool enum_redeclaration_ok(NameId name, u32 at, bool scoped, std::optional<QualType> fixed, bool definition);

  // An enumeration definition, or a namespace-scope opaque declaration ([dcl.enum]). A definition
  // can have declarators after the enumerator list. In a class (`cls`), it is a member.
  void enum_declaration(EntityId cls);

  void enum_declarators(EntityId cls, QualType t, u32 at, bool td);

  void static_assert_declaration() {
    // [expr.prim.lambda.closure]: the surrounding class or namespace owns the assertion's
    // closures for lookup. The assertion has no name that can give them linkage.
    const EntityId around = s_.current_class != EntityId::none ? s_.current_class : ns_entity();
    const Fp128 discriminator =
        ast::mix(ast::seed("ycxx.parse.static-assert-closure"), s_.world().ins.items.fp(p_->id(k_)));
    const sema::Sema::ClosureOwnerScope owner(s_, sema::Sema::ClosureOwner{around, ast::Linkage::internal, discriminator});
    tree_ = ps_.static_assert_declaration().id;
    if (!ps_.at_end()) s_.diag(ps_.pos(), Diag::unexpected_token, ps_.kind());
  }

  // A member-declaration ([class.mem.general]) of the class item enclosing this one.
  void member_declaration();

  void member_declarators(const DeclSpec& spec, const ast::DeclSema& c, bool fields_only = false,
                          const std::optional<Program::ClassAlignment>& alignment = std::nullopt);

  std::optional<u8> bit_field(const DeclSpec& spec, const parse::Declarator& d, EntityId owner);
  bool unnamed_bit_field(const DeclSpec& spec, EntityId owner);

  EntityId introduce_namespace_class(NameId name) {
    EntityId entity = class_entity(name);
    if (p_->in_attributed_namespace(k_)) p_->unapplied_declaration_attributes_.insert(entity);
    return entity;
  }

  // A friend declaration in class `c` ([class.friend]): `friend class X;` or `friend X;`, a class
  // (declared in the enclosing namespace when lookup finds none, [dcl.type.elab]/4), or a function
  // declaration, of a namespace-scope function or of another class's member. The friend is not a
  // member, and the declaration makes no name visible to ordinary lookup ([class.friend]/7).
  void friend_declaration();

  // `template <…> friend class X;` ([temp.friend]/1), in a class or a class template: every
  // specialization of class template X, from its primary or a partial specialization, is a friend,
  // so its members can name the class's private and protected members ([class.friend]/2).
  // Unqualified, lookup for X does not leave the innermost enclosing namespace ([dcl.type.elab]/4);
  // when it finds no class template there, X is one of that namespace, which the declaration does
  // not make visible ([dcl.meaning.general]/2.3): a later declaration of the template there names
  // it. Qualified, `N::X` is a class template N declared earlier.
  // The template-heads must agree ([temp.over.link]/6); their constraints are not compared yet
  // (#1182). `friend_class_template_rest` is the declaration after its head, at `at`.
  void friend_class_template();
  void friend_class_template_rest(u32 at);

  // The paired binders in a namespace template and its friend declaration. A friend inside a
  // class template has an extra enclosing head whose parameters cannot match the namespace
  // template's own parameters, even when those two depths happen to have the same number.
  struct FriendHeadDepth {
    u16 prior, current;
    const FriendHeadDepth* outer;
  };

  static bool same_friend_parameter_depth(u16 a, u16 b, const FriendHeadDepth& head) {
    for (auto h = &head; h; h = h->outer)
      if (h->prior == a || h->current == b) return h->prior == a && h->current == b;
    return false;
  }

  std::optional<bool> same_friend_parameter_value(ConstId a, ConstId b, const FriendHeadDepth& head) {
    auto& values = s_.ins().values;
    if (a == ConstId::none || b == ConstId::none) return a == b;
    const bool dependent_a = values.is_dependent(a), dependent_b = values.is_dependent(b);
    if (!dependent_a || !dependent_b) return a == b;
    if (!values.is<ast::VDepParam>(a) || !values.is<ast::VDepParam>(b)) return std::nullopt;
    const auto x = values.get<ast::VDepParam>(a), y = values.get<ast::VDepParam>(b);
    return x.index == y.index && same_friend_parameter_depth(x.depth, y.depth, head);
  }

  std::optional<bool> same_friend_parameter_args(std::span<const ast::TemplateArg> a, std::span<const ast::TemplateArg> b,
                                                  const FriendHeadDepth& head) {
    using enum ast::TemplateArgKind;
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
      const auto& x = a[i];
      const auto& y = b[i];
      if (x.kind != y.kind) return false;
      std::optional<bool> match;
      if (x.kind == pack)
        match = same_friend_parameter_args(s_.ins().seqs.elements(x.elems), s_.ins().seqs.elements(y.elems), head);
      else if (x.kind == template_ && (x.templ != EntityId::none || y.templ != EntityId::none))
        match = x.templ == y.templ;
      else {
        match = same_friend_parameter_type(x.type, y.type, head);
        if (match == true && x.kind == value) match = same_friend_parameter_value(x.value, y.value, head);
      }
      if (match != true) return match;
    }
    return true;
  }

  // Compare the represented type without substitution, which can erase dependent syntax or
  // accidentally capture a free parameter. None means the represented types cannot be compared.
  std::optional<bool> same_friend_parameter_type(QualType a, QualType b, const FriendHeadDepth& head);

  // [temp.over.link]/6: after pairing each head's own binders, compare the kinds, packs and
  // non-type parameter types. A template template parameter adds another pair of binders.
  std::optional<bool> same_template_head(std::span<const ast::TemplateParamSema> a, std::span<const ast::TemplateParamSema> b,
                                          const FriendHeadDepth* outer = nullptr) {
    if (a.size() != b.size()) return false;
    if (a.empty()) return true;
    const FriendHeadDepth head{a.front().depth, b.front().depth, outer};
    auto templates = s_.templates();
    for (std::size_t i = 0; i < a.size(); ++i) {
      if (a[i].kind != b[i].kind || a[i].pack != b[i].pack) return false;
      if (a[i].kind == ast::TemplateArgKind::value) {
        if (!templates.structural_operand(a[i].type) || !templates.structural_operand(b[i].type)) return std::nullopt;
        if (auto match = same_friend_parameter_type(a[i].type, b[i].type, head); match != true) return match;
      }
      if (a[i].kind == ast::TemplateArgKind::template_) {
        auto left = s_.ins().seqs.elements(a[i].params), right = s_.ins().seqs.elements(b[i].params);
        if (auto match = same_template_head(left, right, &head); match != true) return match;
      }
    }
    return true;
  }

  // A friend function defined in a class template ([temp.friend]/1, [class.friend]/6-7): for each
  // specialization, an inline function of the class's namespace with the arguments substituted
  // into its type, which only argument-dependent lookup finds through the specialization. Its
  // body is instantiated with the class's arguments when it is odr-used ([temp.inst]/4); the
  // class template's own analysis declares the pattern.
  // A friend function template (`own_head`) is the same, a function template of the namespace
  // whose specializations are instantiated from this item.
  void templated_friend(const DeclSpec& spec, const parse::Declarator& d, bool own_head);
  // `template <…> friend R f(…);` ([temp.friend]/1), in a class or a class template's
  // specialization: the function template f of the innermost enclosing namespace whose head and
  // signature these are ([temp.over.link]), with the head at depth 0 as that namespace's
  // declaration of it has it, so both name one entity ([dcl.meaning.general]/2.3). Every
  // specialization of f is a friend ([class.friend]/2). The declaration does not make f visible
  // to ordinary lookup ([namespace.memdef]/3). A class template's definition declares nothing:
  // each specialization declares its own.
  void friend_function_template(const DeclSpec& spec, const parse::Declarator& d);

  // A typedef-name or alias-declaration that is a member of class `c` ([class.mem],
  // [dcl.typedef]): a type of the class's scope, `C::name` outside it.
  // A member alias template's entity is (class, name, head), as a namespace one's is
  // (`alias_template`).
  bool member_alias(const ast::DeclSema& c, NameId name, u32 at, QualType type, bool alias_template = false);

  // [class.compare.default], [class.eq]: a defaulted `operator==` or `operator<=>` of class `cls`, a
  // const member taking `const C&` (the implicit object parameter is the first `const C&`), or a
  // friend taking two `const C&` or two `C`; `operator==` returns `bool` ([class.spaceship] takes
  // any return type of `<=>`).
  bool defaulted_comparison_ok(const parse::Declarator& d, QualType cls, bool member);

  // Whether the item's "body" is `= delete` ([dcl.fct.def.delete]).
  bool deleted_body() const {
    const pp::Region& r = p_->region();
    return it_->has_body() && r.tokens[it_->body_begin].kind == Tk::equal && it_->body_begin + 1 < it_->body_end &&
           r.tokens[it_->body_begin + 1].kind == Tk::kw_delete;
  }

  bool plain_deleted_body() const {
    return deleted_body() && it_->body_end - it_->body_begin == 3 &&
           p_->region().tokens[it_->body_end - 1].kind == Tk::semi;
  }

  // A qualified definition of a namespace member redeclares an earlier declaration in its
  // target namespace or inline namespace set ([dcl.meaning.general], [basic.scope.scope]).
  bool define_namespace_member(const parse::Declarator& d, ast::DeclSema& sem, bool fn, bool definition,
                               u32 ordinal, bool explicit_lang);

  // Whether member `r` is what a definition outside the class defines: a member template when
  // the definition's innermost head is the member's own, with an equivalent head and
  // constraints ([temp.over.link]/4-6), otherwise a member that is no template.
  bool same_template(const sema::MemberDeclRec& r, bool member_template) {
    if (r.is_template != member_template) return false;
    const sema::EntityRec& e = p_->world().entities.rec(r.entity);
    // An explicit specialization of a member names the specialization's member of that type, the
    // one whose constraints are satisfied ([temp.expl.spec]); another definition repeats its
    // trailing requires-clause ([temp.over.link]/6).
    if (!member_template && explicit_)
      return !r.ineligible && (r.constraints == ConstId::none || p_->satisfied(r.constraints, k_).value_or(true));
    if (!member_template) return e.constraints == member_constraints_fp();
    return e.head == head_fp(s_.template_scopes.back()) && e.constraints == associated_constraints_fp();
  }
  // A constructor or destructor defined outside its class: `N::C::C(…)`, `C::~C()`.
  void out_of_class_special(QualType cls, u32 next, u16 flags, const DeclAttributes& attributes = {});

  bool check_destructor_specialization(const sema::ClassRec& cls, const sema::MemberDeclRec& member,
                                       Parser::Suffix& suffix, u32 name_at, bool definition,
                                       DeclAttributes* trailing_out = nullptr);

  // `namespace N { … }` ([namespace.def]): the namespace its members belong to.
  // A namespace's or linkage block's `}` ([namespace.def], [dcl.link]): the splitter cut the item
  // at the end of the file without one.
  void braces_closed() {
    const pp::Region& r = p_->region();
    if (it_->brace_end <= it_->brace_begin) return;
    int depth = 0;
    for (u32 t = it_->brace_begin; t < it_->brace_end; ++t) {
      Tk k = r.tokens[t].kind;
      depth += k == Tk::l_brace ? 1 : k == Tk::r_brace ? -1 : 0;
    }
    if (depth > 0) {
      ps_.seek(it_->brace_end);
      ps_.expect(Tk::r_brace);
    }
  }

  void namespace_definition();

  // The head of a namespace definition ([namespace.def.general]): `inline_opt namespace attributes_opt
  // identifier_opt attributes_opt {`, or a nested-namespace-definition, `namespace a :: inline_opt b
  // … {`, which has no attributes and no leading `inline`.
  bool namespace_head_ok();

  // An array's innermost element type; any other type itself.
  QualType element_type(QualType t) {
    while (s_.types().is_array(t)) t = s_.types().rec(t).inner;
    return t;
  }

  // Constructors and destructors have no return type. Look past their specifiers before
  // ordinary declaration parsing can read the class's name as a type.
  u32 constructor_start() {
    u32 next = ps_.past_attributes(0);
    while (ps_.kind(next) == Tk::kw_constexpr || ps_.kind(next) == Tk::kw_consteval || ps_.kind(next) == Tk::kw_inline ||
           ps_.kind(next) == Tk::kw_static || ps_.kind(next) == Tk::kw_virtual || ps_.kind(next) == Tk::kw_explicit) {
      // `explicit ( constant-expression )` ([dcl.fct.spec]).
      if (ps_.kind(next) == Tk::kw_explicit && ps_.kind(next + 1) == Tk::l_paren) next = ps_.past_parentheses(next + 1) - 1;
      next = ps_.past_attributes(next + 1);
    }
    return next;
  }

  // Check the shape of a qualified constructor before looking up its scope. A declaration with
  // a qualified return type normally has a declarator between that type and the parameter list.
  bool qualified_constructor_ahead(u32 next) {
    if (!ps_.qualified_ahead(next)) return false;
    if (ps_.kind(next) == Tk::coloncolon) ++next;
    while (ps_.kind(next) == Tk::identifier) {
      u32 after = next + 1;
      if (ps_.kind(after) == Tk::less) after = ps_.past_template_args(after);
      if (ps_.kind(after) != Tk::coloncolon) break;
      next = after + 1;
    }
    if (ps_.kind(next) == Tk::tilde) ++next;
    return ps_.kind(next) == Tk::identifier && ps_.kind(next + 1) == Tk::l_paren;
  }

  // `explicit_at`, for a constructor: where its explicit-specifier is, and in `explicit_spec` what
  // it says.
  std::optional<u16> constructor_flags(u32 count, bool destructor, std::optional<u32>* virtual_at = nullptr,
                                       std::optional<u32>* explicit_at = nullptr,
                                       parse::Parser::ExplicitSpec* explicit_spec = nullptr,
                                       DeclAttributes* attributes = nullptr);

  // A constructor's noexcept-specifier. In a template, a condition is kept as tokens in
  // `fs.noexcept_tokens` and evaluated for each specialization when it is needed
  // ([except.spec]/13, [temp.inst]/14), as an ordinary member function's is.
  bool constructor_exception_specifier(parse::Parser::Suffix& fs, QualType cls, bool& ok) {
    if (!ps_.is(Tk::kw_noexcept)) return false;
    if (s_.templated() && ps_.kind(1) == Tk::l_paren) {
      ps_.exception_specifier(fs, ok, /*defer=*/true);
      if (ps_.is(Tk::kw_noexcept) || ps_.is(Tk::kw_throw)) {
        ps_.unsupported(ps_.pos());
        ok = false;
      }
      return false;
    }
    s_.push_scope();
    for (const parse::Param& p : fs.params)
      if (p.name != s_.no_name()) s_.declare_local(p.name, p.type, sema::local_flag::parameter, p.at, false);
    const auto saved_this = std::exchange(s_.this_type, s_.types().pointer(cls));
    ps_.exception_specifier(fs, ok);
    const bool nonthrowing = ok && ps_.noexcept_value(fs.noexcept_condition, ok);
    s_.this_type = saved_this;
    s_.pop_scope();
    if (ps_.is(Tk::kw_noexcept) || ps_.is(Tk::kw_throw)) {
      ps_.unsupported(ps_.pos());
      ok = false;
    }
    return nonthrowing;
  }

  // The declarator's tokens end at the body.
  bool finish_member_definition_declarator(DeclAttributes* trailing_out = nullptr) {
    const u32 at = ps_.pos();
    DeclAttributes trailing;
    ps_.skip_attributes(&trailing, Parser::attr_std | Parser::attr_gnu);
    if (trailing.has_any_init_priority()) {
      s_.diag(at, Diag::attributes_not_allowed);
      return false;
    }
    if (trailing_out) trailing_out->merge(trailing);
    if (ps_.at_end()) return true;
    ps_.unsupported(ps_.pos());
    return false;
  }

  // A specialization being instantiated has its substituted base, dependent in the pattern or not.
  const sema::ClassRec* direct_polymorphic_base(EntityId cls) {
    std::vector<EntityId> bases = q_.defining_bases(cls);
    if (inst_)
      if (const auto own = p_->instantiating_bases_.find(cls); own != p_->instantiating_bases_.end()) {
        bases.clear();
        for (const sema::BaseRec& x : own->second) bases.push_back(x.cls);
      }
    const auto* base = bases.size() == 1 ? p_->classes_.find(bases.front()) : nullptr;
    return base && base->polymorphic ? base : nullptr;
  }
  // The records of the direct bases of the class being defined, in declaration order.
  std::vector<const sema::ClassRec*> direct_base_records(EntityId cls) {
    std::vector<const sema::ClassRec*> out;
    if (inst_)
      if (const auto own = p_->instantiating_bases_.find(cls); own != p_->instantiating_bases_.end()) {
        for (const sema::BaseRec& x : own->second)
          if (const auto* r = p_->classes_.find(x.cls)) out.push_back(r);
        return out;
      }
    for (EntityId b : q_.defining_bases(cls))
      if (const auto* r = p_->classes_.find(b)) out.push_back(r);
    return out;
  }
  // [class.virtual]/2: a destructor overrides a base's virtual destructor, through any base.
  bool overrides_virtual_destructor(EntityId cls) {
    return std::ranges::any_of(direct_base_records(cls), &sema::ClassRec::virtual_destructor);
  }

  // [class.virtual]: neither name hiding nor access cuts off overriding. A base declaring a
  // match hides the matches of its own bases, which it overrides; the first base in
  // declaration order to declare or inherit one gives the member that is recorded.
  const sema::MemberDeclRec* overridden_member(EntityId cls, const parse::Declarator& d) {
    const auto& types = s_.types();
    const bool conversion = s_.ins().names.spelling(d.name) == lex::conversion_function_name;
    const auto search = [&](this auto&& self, const sema::ClassRec& base) -> const sema::MemberDeclRec* {
      if (!base.polymorphic) return nullptr;
      auto match = std::ranges::find_if(base.members, [&](const sema::MemberDeclRec& member) {
        return member.is_virtual && !member.is_dtor && member.name == d.name &&
               same_function_parameters(member.type, d.type) &&
               (!conversion || types.canonical(types.rec(member.type).inner) == types.canonical(types.rec(d.type).inner));
      });
      if (match != base.members.end()) return &*match;
      for (const sema::BaseRec& edge : base.bases)
        if (const auto* next = p_->classes_.find(edge.cls))
          if (const auto* found = self(*next)) return found;
      return nullptr;
    };
    for (const sema::ClassRec* base : direct_base_records(cls))
      if (const auto* found = search(*base)) return found;
    return nullptr;
  }

  bool validate_override(const parse::Declarator& d, const sema::MemberDeclRec& overridden, bool immediate) {
    if (overridden.is_final) {
      s_.diag(d.name_at, Diag::virtual_override_final);
      return false;
    }
    if (immediate != overridden.is_consteval) {  // [class.virtual]
      s_.diag(d.name_at, Diag::virtual_override_consteval);
      return false;
    }
    const auto& types = s_.types();
    const auto derived = types.rec(d.type);
    const auto base = types.rec(overridden.type);
    // In a class template's definition, a dependent return type or condition is its specializations' to check.
    if (types.is_dependent(derived.inner) || (!inst_ && !s_.template_scopes.empty() && d.has_noexcept)) return true;
    if (types.canonical(derived.inner) != types.canonical(base.inner)) {
      s_.diag(d.name_at, Diag::virtual_override_return);
      return false;
    }
    if (!d.noexcept_tokens && base.fn_noexcept && !derived.fn_noexcept) {
      s_.diag(d.name_at, Diag::virtual_override_noexcept);
      return false;
    }
    return true;
  }

  bool virtual_member_scope(EntityId cls, u32 at) {
    if (member_template_) {
      s_.diag(at, Diag::virtual_member_template);
      return false;
    }
    if (p_->class_rec_is_union(it_->parent)) {
      s_.diag(at, Diag::virtual_union_member);
      return false;
    }
    const auto& definition = p_->items().items[it_->parent];
    const bool specialized = !s_.template_scopes.empty() || inst_ || definition.specialization;
    const bool outside_member_template = definition.template_depth == 1 && !definition.specialization &&
                                         definition.qualifier_begin < definition.qualifier_end;
    const EntityId scope = specialized && !outside_member_template ? s_.world().entities.rec(cls).scope
                                                                   : p_->outermost_class_scope(cls);
    // Its bases' layouts are checked where it is laid out (#1154).
    if (!p_->is_namespace(scope)) {
      s_.diag(at, Diag::not_supported, Tk::kw_virtual);
      return false;
    }
    return true;
  }

  // The condition of a virtual member's deferred noexcept-specifier, with the specialization's
  // arguments bound and the parameters in scope ([except.spec]).
  void read_deferred_noexcept(parse::Declarator& d) {
    const u32 resume = ps_.index();
    ps_.seek(d.noexcept_tokens->first);
    s_.push_scope();
    for (const parse::Param& p : d.params) s_.declare_local(p.name, p.type, sema::local_flag::parameter, 0, false);
    Parser::Suffix suffix;
    ps_.exception_specifier(suffix, d.ok);
    s_.pop_scope();
    ps_.seek(resume);
    d.noexcept_condition = suffix.noexcept_condition;
    d.noexcept_tokens.reset();
  }

  // Whether the class being defined has a dependent base in its template pattern.
  bool has_dependent_base() {
    if (inst_ || s_.template_scopes.empty()) return false;
    const auto base = p_->class_base_patterns_.find(it_->parent);
    return base != p_->class_base_patterns_.end() && std::ranges::any_of(base->second, [&](const Program::ClassBasePattern& b) {
      return b.base.is_pack_expansion != 0 || s_.types().is_dependent(b.base.type);
    });
  }

  // In a class template's definition, a base or a signature can be dependent: each specialization
  // checks what its member overrides ([temp.res.general]).
  bool may_override_dependent_base(bool dependent_member) {
    if (inst_ || s_.template_scopes.empty()) return false;
    const auto base = p_->class_base_patterns_.find(it_->parent);
    return base != p_->class_base_patterns_.end() &&
           (dependent_member || std::ranges::any_of(base->second, [&](const Program::ClassBasePattern& b) {
              return b.base.is_pack_expansion != 0 || s_.types().is_dependent(b.base.type);
            }));
  }

  // The constructor and destructor path supports its existing override checks only.
  bool member_virt_specifiers(bool overrides, std::optional<u32>* final_at = nullptr, bool dependent_member = false) {
    bool written_override = false;
    while (ps_.is(Tk::identifier)) {
      const auto spelling = s_.ins().names.spelling(ps_.name_of(ps_.tok()));
      const bool is_final = spelling == "final";
      if (!is_final && spelling != "override") break;
      if (member_template_ || (is_final && !final_at)) {
        ps_.unsupported(ps_.pos());
        return false;
      }
      if (is_final) {
        if (*final_at) {
          s_.diag(ps_.pos(), Diag::duplicate_final);
          return false;
        }
        *final_at = ps_.pos();
      } else {
        if ((!overrides && !may_override_dependent_base(dependent_member)) || written_override) {
          s_.diag(ps_.pos(), written_override ? Diag::duplicate_override : Diag::override_without_base);
          return false;
        }
        written_override = true;
      }
      ps_.bump();
    }
    return true;
  }

  // A constructor or destructor declared in class `c` ([class.ctor], [class.dtor]), possibly
  // deleted ([dcl.fct.def.delete]).
  void special_member(const ast::DeclSema& c, bool ctor, u16 flags, std::optional<u32> virtual_at,
                      parse::Parser::ExplicitSpec explicit_spec, const DeclAttributes& attributes = {});

  // Require directly spelled scalar types for the first native virtual definitions. Canonical
  // types erase attributes and mode changes carried by aliases.
  bool plain_virtual_signature(const items::Item& source, u32 type_end, u32 name_at, bool check_exception);

  bool native_virtual_definition(EntityId cls, const sema::ClassRec& record, EntityId function,
                                 const parse::Declarator& d, const ast::DeclSema& sem);

  // A qualified declarator `C::m` outside its class: the definition of a member function or a
  // static data member C declares ([class.mfct], [class.static.data]), with its entity and flags.
  bool define_member(const DeclSpec& spec, const parse::Declarator& d, ast::DeclSema& sem, bool fn, bool definition,
                     bool has_init);

  void remember_member_defaults(EntityId entity, std::span<const parse::Param> params) {
    if (std::ranges::none_of(params, [](const parse::Param& p) { return p.default_tokens.has_value(); })) return;
    auto& tokens = p_->member_default_tokens_[entity];
    auto& starts = p_->member_default_starts_[entity];
    for (const auto& p : params) {
      tokens.push_back(p.default_tokens);
      starts.push_back(p.default_tokens ? std::optional(p.default_tokens->first) : std::nullopt);
    }
  }

  bool attach_function_annotations(ast::DeclSema& declaration, const DeclSpec& spec,
                                   const parse::Declarator& d, bool supported) {
    if (spec.annotations.empty() && d.annotations.empty()) return true;
    const u32 at = (spec.annotations.empty() ? d.annotations : spec.annotations).front().offset;
    if (!supported) {
      s_.diag(at, Diag::annotation_not_supported);
      return false;
    }
    std::vector<ast::AnnotationSema> occurrences = spec.annotations;
    occurrences.insert(occurrences.end(), d.annotations.begin(), d.annotations.end());
    declaration.annotations = b_.seq(std::span<const ast::AnnotationSema>(occurrences));
    return true;
  }

  // [dcl.init.aggr]/1, [dcl.constexpr]: the supported direct-list static initialization has
  // only flat, public fields whose values fit the static integer representation.
  bool supports_static_constexpr_aggregate(QualType type) {
    auto& types = s_.types();
    if (!types.is_class(type) || types.is_dependent(type)) return false;
    const auto* record = s_.class_rec(types.class_of(type));
    return record && !record->union_ && !record->closure && !record->user_ctors &&
           !record->layout_requires_virtual_support && !record->unapplied_layout && record->bases.empty() &&
           record->destructor_usable && record->destructor == EntityId::none &&
           std::ranges::all_of(record->fields, [&](const sema::FieldRec& field) {
             const QualType field_type = types.canonical(field.type);
             return record->access_of(field.entity) == ast::Access::public_ && field.bit_width == 0 &&
                    !sema::Types::is_volatile(field_type) && types.is_integral(field_type) &&
                    sema::shape(s_.world().target, *types.builtin_of(field_type)).bits <= 64;
           });
  }

  // A member function or static data member of class `c` declared in its class ([class.mfct],
  // [class.static]).
  bool member_function_or_static(const DeclSpec& spec, parse::Declarator& d, ast::DeclSema c, bool is_virtual,
                                 bool is_final, const sema::MemberDeclRec* overridden);

  // `template<…> static T v = initializer;`: a static data member template ([temp.mem],
  // [class.static.data]), a variable template of class `c` ([temp.pre]/2). Its initializer is a
  // pattern ([temp.res]); each specialization's is instantiated from it when used
  // (`Program::variable_instance`, [temp.inst]/7).
  // A partial specialization of one is analysed the same way, as its entity `partial`.
  bool static_member_template(const DeclSpec& spec, parse::Declarator& d, ast::DeclSema c, ast::DeclSema& sem, u16 flags,
                              std::optional<EntityId> partial = std::nullopt);

  // Whether the class already has a member named `n`: in this item, or an earlier member item
  // ([class.mem.general]: a member is declared once).
  // A member function `function` (its type) clashes only with a member that is not a function or
  // one of the same type ([class.mem.general]/5, [over.load]).
  // A union cannot have a reference member ([class.union.general]). Completing a named
  // union checks whether it has a written destructor for nontrivial variants.
  bool variant_member(const parse::Declarator& d);
  const ast::ItemSema& earlier_sema(u32 m) { return earlier(m); }

  bool member_declared(NameId n, std::optional<QualType> function = std::nullopt, bool compare_parameters = false,
                       bool is_static = false);

  // A template-head's identity ([temp.over.link]): its parameters' kinds and non-type parameters'
  // types, not their names or defaults.
  sema::Fp128 head_fp(std::span<const ast::TemplateParamSema> ps) {
    sema::Fp128 f = ast::seed("ycxx.sema.TemplateHead");
    for (const ast::TemplateParamSema& p : ps) {
      f = ast::mix(ast::mix(ast::mix(f, std::to_underlying(p.kind)), p.pack), std::to_underlying(p.placeholder));
      if (p.kind == ast::TemplateArgKind::value) f = ast::mix(f, s_.types().fp(s_.types().canonical(p.type)));
      // A template template parameter's own head ([temp.over.link]/6).
      if (p.kind == ast::TemplateArgKind::template_) {
        if (p.concept_template) f = ast::mix(f, ast::seed("ycxx.sema.concept-template-parameter"));
        f = ast::mix(f, head_fp(s_.world().ins.seqs.elements(p.params)));
      }
    }
    return f;
  }

  // An earlier member item of the same class: the class's own record of it, or in an
  // instantiation the specialization's, which `class_content` analysed first. An
  // access-specifier declares nothing, and has no instantiation of its own.
  const ast::ItemSema& earlier(u32 m) {
    if (inst_ && p_->items().items[m].kind != ItemKind::access_spec) return p_->class_member_sema(m, inst_->spec);
    return p_->item_sema(m).value;
  }

  ast::DeclSema empty_declaration() {
    ast::DeclSema d = invalid_decl();
    d.type = s_.builtin(sema::Builtin::void_);  // an interned type, for the record's fingerprint
    d.attributes = b_.seq(std::span<const NodeId>{});
    d.params = b_.seq(std::span<const ast::ParamSema>{});
    d.template_params = b_.seq(std::span<const ast::TemplateParamSema>{});
    return d;
  }

  // The rest of the skeleton's names get empty records, so ordinals stay aligned.
  void bad() {
    while (decls_.size() < it_->names.size()) decls_.push_back(empty_declaration());
  }

  bool allocation_declaration_ok(const DeclSpec& spec, const parse::Declarator& d, LangLinkage lang,
                                 std::string_view name);
  // A class-specific allocation or deallocation function ([class.free]), implicitly static.
  bool member_allocation_ok(const DeclSpec& spec, const parse::Declarator& d, std::string_view name);
  bool destroying_tag(QualType t);

  // The early bound needs the scalar clause count. A pack can change that count, and naming
  // the primary needs lookup at its declaration point, which this early parse cannot supply.
  bool fixed_scalar_array_initializer(std::string_view declarator_name) {
    u32 depth = 1;  // the opening brace
    for (u32 ahead = 1; depth != 0; ++ahead) {
      const Tk token = ps_.kind(ahead);
      if (token == Tk::ellipsis || token == Tk::eof ||
          (token == Tk::identifier && p_->region().name(ps_.tok(ahead)) == declarator_name))
        return false;
      // Array clauses cannot have designators. Keep their usual diagnostics before replay.
      if (depth == 1 && token == Tk::period &&
          (ps_.kind(ahead - 1) == Tk::l_brace || ps_.kind(ahead - 1) == Tk::comma))
        return false;
      if (token == Tk::l_brace) ++depth;
      if (token == Tk::r_brace) --depth;
    }
    return true;
  }

  // One init-declarator at namespace scope; false after an error that leaves no record.
  bool declare(const DeclSpec& spec, parse::Declarator d, LangLinkage lang, bool explicit_lang,
               bool is_function_def, bool ordinary_friend = false);

  // Variable `d` declared with a placeholder type: its initializer parsed (`= e` into `expr`,
  // `{e}` into `list`) and its type deduced from it ([dcl.type.auto.deduct]); several declarators
  // deduce one type for the placeholder (/2). False after a diagnosed error.
  // A variable template's definition (`pattern`) keeps the placeholder while its initializer is
  // dependent: each specialization deduces its own type (`Program::specialization_type`).
  bool deduce_variable(parse::Declarator& d, std::unique_ptr<sema::Braced>& list, std::optional<Ex>& expr, bool pattern = false);
  // A deduced class type's initializer that `deduce_variable` read: its form, and a parenthesized
  // list's `(` and arguments ([dcl.type.class.deduct]).
  std::optional<sema::Construction> early_form_;
  std::optional<std::pair<u32, std::vector<Ex>>> early_args_;
  // The owner of the closure types of the lambdas in namespace-scope variable `e`'s initializer:
  // of vague linkage when `shared`, a definition that may appear in several units, and `e` has
  // external linkage (docs/design/closures.md, decision 4).
  sema::Sema::ClosureOwner variable_closures(EntityId e, bool shared) {
    const bool external = shared && s_.world().entities.rec(e).linkage == ast::Linkage::external;
    return {e, external ? ast::Linkage::external : ast::Linkage::internal};
  }
  // The declarator of an explicit specialization ([temp.expl.spec]): `sem` becomes the declaration
  // of the specialization of the function or variable template it names. A function template's
  // arguments are deduced from the declared type ([temp.deduct.decl]), after any given; of several
  // templates whose specialization it can be, the most specialized ([temp.func.order]).
  bool explicit_declaration(const DeclSpec& spec, const parse::Declarator& d, ast::DeclSema& sem, u16 flags, bool fn,
                            bool definition, bool has_init);

  // [basic.start.main]
  void check_main(const DeclSpec& spec, const ast::DeclSema& sem, const parse::Declarator& d, LangLinkage lang) {
    sema::Types& types = s_.types();
    const sema::TypeRec& r = types.rec(sem.type);
    if (!types.is(r.inner, Builtin::int_) || sema::Types::cv(r.inner) != sema::Cv::none)
      s_.diag(d.name_at, Diag::main_return_type);
    QualType charpp = types.pointer(types.pointer(s_.builtin(Builtin::char_)));
    bool ok = !r.variadic && (r.params.empty() || (r.params.size() == 2 && types.is(r.params[0], Builtin::int_) &&
                                                   r.params[1] == charpp));
    if (!ok) s_.diag(d.name_at, Diag::main_parameters);
    if (spec.is_static) s_.diag(spec.begin, Diag::main_specifier, Tk::kw_static);
    if (spec.is_inline) s_.diag(spec.begin, Diag::main_specifier, Tk::kw_inline);
    if (spec.is_constexpr) s_.diag(spec.begin, Diag::main_specifier, Tk::kw_constexpr);
    if (spec.is_consteval) s_.diag(spec.begin, Diag::main_specifier, Tk::kw_consteval);
    if (lang == LangLinkage::c) s_.diag(d.name_at, Diag::main_linkage);
  }

  // `context_dependent` false: none for a value that holds only in constant evaluation.
  std::optional<ConstId> constant_initializer(Ex e, bool context_dependent = true) {
    const auto evaluated = sema::Evaluator(s_, q_).evaluate_initializer(e);
    if (!context_dependent && evaluated.observed_constant_context) return std::nullopt;
    return evaluated.value;
  }

  Program* p_;
  u32 k_;
  const items::Item* it_;
  Result<ast::ItemSema> out_;
  ast::Builder b_;
  AtItem q_;
  sema::Sema s_;
  Parser ps_;
  std::vector<ast::DeclSema> decls_;
  std::vector<Ex> declarators_;
  NodeId tree_ = NodeId::none;  // the root when it is not a DeclGroup (a static_assert)
  NameId asm_hidden_symbol_{~u32{0}};
  u32 asm_directive_at_ = 0;
  std::optional<Program::ClassInstantiation> inst_;
  std::optional<Program::VarInstantiation> var_;
  // Analysing a member item again for one static data member's value (`Program::member_value`):
  // the ordinal of the declarator whose initializer is instantiated.
  std::optional<u32> member_value_;
  std::optional<Program::MemberDemand> member_layout_demand_;
  bool member_initial_value_ = false;
  // The member declaration being analysed is a member template's ([temp.mem]).
  bool member_template_ = false;
  // An abbreviated function template's invented parameters' type-constraints ([dcl.fct]/22).
  std::vector<ConstId> abbreviated_constraints_;
  // Reads a function declaration's declarator, whose placeholder parameters make it an abbreviated
  // function template ([dcl.fct]/22): their invented parameters extend the template's own head, or
  // make one inside the enclosing heads. Returns whether any were invented.
  template <class Read> bool abbreviated_declarator(bool own_head, Read read, parse::Declarator& d) {
    return abbreviated_parameters(own_head, [&] { d = read(); });
  }
  // The same for a constructor's parameter-declaration-clause, read by `read` ([class.ctor]).
  template <class Read> bool abbreviated_parameters(bool own_head, Read read) {
    Parser::AbbreviatedHead head;
    head.open = !own_head;
    struct Reset {
      Parser& ps;
      ~Reset() { ps.abbreviated = nullptr; }
    } reset{ps_};
    ps_.abbreviated = &head;
    read();
    ps_.abbreviated = nullptr;
    abbreviated_constraints_ = std::move(head.constraints);
    return head.invented > 0;
  }
  // The declaration has two template-heads: a member template of a class template's definition.
  bool two_heads_ = false;
  // An abbreviated member template of a class template, defined outside it after only the
  // class's head: its invented parameters made the second head ([dcl.fct]/22, [temp.mem]/1).
  bool second_head_invented_ = false;  // set by `qualified_hook` for a class template's member
  void abbreviated_second_head() {
    p_->set_outer_heads(k_, {s_.template_scopes.front()});
    member_template_ = true;
    two_heads_ = true;
  }
  bool single_linkage_spec_ = false;  // `extern "C" declaration` without braces
  std::optional<QualType> auto_replaced_;  // what the declarators' placeholder deduced
  bool template_ = false;             // the declaration is a template-declaration ([temp.pre])
  bool explicit_ = false;             // an explicit specialization ([temp.expl.spec])
  ConstId head_requires_ = ConstId::none;      // the template-head's requires-clause, in normal form
  ConstId trailing_requires_ = ConstId::none;  // the declarator's
  ast::WrittenConstraint head_constraint_{}, trailing_constraint_{};
  sema::Fp128 constraints_fp_{};               // their tokens' fingerprint, for identity
  bool associated_ = false;                    // `associated_constraints` has completed it
  ConstId partial_constraints_ = ConstId::none;  // a partial specialization's, from `partial_arguments`
  sema::Fp128 partial_constraints_fp_{};
};

const Result<ast::ItemSema>& Program::item_sema(u32 item) {
  // A local class's items after its block's analysis, which defines the class first.
  if (!item_cells_[item]) {
    if (const u32 l = local_class_item(item); l != items::none) local_class(l);
    const items::Item& it = items_->items[item];
    if (it.kind == ItemKind::enum_def && it.local_owner != items::none && !local_enums_.contains(item))
      analyze_local_owner(it.local_owner);
  }
  if (!item_cells_[item]) {
    // A cycle is an internal error (§A2).
    contract_assert(std::ranges::find(running_, item) == running_.end());
    running_.push_back(item);
    ItemAnalysis analysis(*this, item);
    item_cells_.at(item) = analysis.run();
    if (analysis.class_assertion_failure()) items_with_failed_assertion_dependencies_.insert(item);
    running_.pop_back();
  }
  return *item_cells_[item];
}

// The local class whose class-specifier is at region token `index` in a block of item `owner`,
// analysed by `s` ([class.local], docs/design/local-classes.md): its entity is local to the function
// (or lambda) whose block it is in, numbered among that function's local classes of its name; its
// name is declared in the block; then the class is defined, as its item.
std::optional<Parser::LocalType> Program::define_local_class(u32 owner, u32 index, sema::Sema& s, u32 at) {
  u32 c = items::none;
  for (u32 m : items_->items[owner].members)
    if (items_->items[m].local_owner == owner && items_->items[m].begin == index) c = m;
  if (c == items::none) return std::nullopt;
  Parser::LocalType out{std::nullopt, items_->items[c].end, items_->items[c].anonymous_union_variable};
  auto block = std::make_shared<sema::OuterBlock>(s.outer_block_here());
  const EntityId scope = block->function;
  if (scope == EntityId::none) {
    s.diag(at, Diag::not_supported, r_->tokens[index].kind);  // a local class with no function around it
    return out;
  }
  NameId name = s.no_name();
  for (const items::DeclName& n : items_->items[c].names)
    if ((n.flags & items::name_flag::type) && !n.name.empty()) {
      name = w_->ins.names.intern(n.name);
      break;
    }
  // `typedef struct { … } T;`: the class has T for its name for linkage purposes ([dcl.typedef]/9).
  const u32 alias = items_->items[c].typedef_linkage_name;
  const bool typedef_unnamed = alias != items::none;
  if (typedef_unnamed) name = w_->ins.names.intern(r_->name(r_->tokens[alias]));
  // In a templated function's specialization, the class is instantiated with it ([temp.inst]/3):
  // its members are the definition's, analysed again with the arguments bound.
  if (!block->templated && !block->template_scopes.empty()) {
    if (!local_classes_.contains(c)) return out;  // the definition, analysed first, failed
    EntityId e = EntityId::none;
    u32 ordinal = 0;
    for (const auto& [key, l] : local_instances_) {
      const sema::EntityRec& r = w_->entities.rec(EntityId(key));
      if (r.scope != scope || r.name != name) continue;
      if (l.item == c) e = EntityId(key);
      else ++ordinal;
    }
    if (e == EntityId::none) e = local_class_entity(s, scope, name, ordinal, false, typedef_unnamed);
    const QualType type = w_->types.class_type(e);
    if (name != s.no_name() && !typedef_unnamed) s.local_class_tag(name, type, at + 1);
    if (!local_instances_.contains(std::to_underlying(e))) {
      const auto params = block->template_scopes.back();
      const sema::Bindings args = block->template_args;
      local_instances_.emplace(std::to_underlying(e), LocalInstance{c, std::move(block)});
      classes_.record_class_key(e, class_rec_is_union(c));
      replay_class(e, c, end(), params, args);
    }
    if (classes_.is_defined(e)) out.type = type;
    return out;
  }
  EntityId e = EntityId::none;
  if (auto known = local_classes_.find(c); known != local_classes_.end() && w_->entities.rec(known->second.entity).scope == scope) {
    e = known->second.entity;
  } else if (auto declared = name != s.no_name() && !typedef_unnamed ? s.innermost_block_type(name) : std::nullopt;
             declared && w_->types.is_class(*declared) && local_declared_.contains(w_->types.class_of(*declared)) &&
             !classes_.is_defined(w_->types.class_of(*declared))) {
    e = w_->types.class_of(*declared);  // declared earlier in this block by `class-key name` ([class.name]/3)
  } else {
    e = local_class_entity(s, scope, name, local_class_ordinal(scope, name), block->templated, typedef_unnamed);
  }
  local_classes_[c] = {e, std::move(block)};
  const QualType type = w_->types.class_type(e);
  if (name != s.no_name() && !typedef_unnamed) s.local_class_tag(name, type, at + 1);
  const auto& head = item_sema(c);
  if (w_->ins.seqs.size(head.value.decls) == 0) return out;
  class_def(c);
  out.type = type;
  return out;
}

// The declaration of friend `f` of a class: the one its class template's specialization made
// ([temp.friend]), else its own.
std::optional<ast::DeclSema> Program::friend_decl(const ast::MemberRec& f) {
  // An implicit `operator==` shares its `<=>`'s declaration item ([class.compare.default]/5).
  if (const auto equality = implicit_equalities_.find(f.entity); equality != implicit_equalities_.end())
    return equality->second.definition.decl;
  if (member_patterns_.contains(std::to_underlying(f.entity))) return class_friend(f.entity);
  if (befriended_templates_.contains(std::to_underlying(f.entity))) return befriended_template_decl(f.entity);
  return decl_sema(f.decl);
}

std::optional<ast::DeclSema> Program::befriended_template_decl(EntityId f) {
  const auto b = befriended_templates_.find(std::to_underlying(f));
  if (b == befriended_templates_.end()) return std::nullopt;
  if (const auto cell = class_member_cells_.find(std::pair(b->second.item, std::to_underlying(b->second.spec)));
      cell != class_member_cells_.end())
    for (const ast::DeclSema& d : w_->ins.seqs.elements(cell->second.value.decls))
      if (d.entity == f && (d.flags & sema::decl_flag::friend_)) return completed_declaration(d);
  return std::nullopt;
}

// The declaration a class template specialization made of the friend function or function
// template `f` it defines, if it is one (#259).
std::optional<ast::DeclSema> Program::class_friend(EntityId f) {
  auto m = member_patterns_.find(std::to_underlying(f));
  if (m == member_patterns_.end()) return std::nullopt;
  auto cell = class_member_cells_.find(std::pair(m->second.item, std::to_underlying(m->second.spec)));
  if (cell == class_member_cells_.end()) return std::nullopt;
  for (const ast::DeclSema& d : w_->ins.seqs.elements(cell->second.value.decls))
    if (d.entity == f && (d.flags & sema::decl_flag::friend_)) return completed_declaration(d);
  return std::nullopt;
}

std::optional<ast::DeclSema> Program::decl_sema(DeclId d) {
  if (ast::class_of(d.ord) == ast::DeclClass::injected) {
    const auto source = std::ranges::find(source_imports_, index(d.item), &SourceImport::item);
    if (source != source_imports_.end() && ast::number_of(d.ord) < source->exports.size()) {
      const auto& entry = source->exports[ast::number_of(d.ord)];
      ast::DeclSema declaration = entry.declaration;
      if (declaration.kind == ast::DeclKind::namespace_) {
        const std::string name(w_->ins.names.spelling(entry.name));
        const std::string path = entry.scope.empty() ? name : entry.scope + "::" + name;
        if (clang_namespaces_.empty()) declaration.entity = namespace_entity(path);
        else {
          auto profile = entry.inline_scopes;
          if (entry.inline_namespace) profile.push_back(path);
          declaration.entity = namespace_lookup_entity(path, profile);
        }
      }
      return declaration;
    }
    return std::nullopt;
  }
  if (ast::class_of(d.ord) != ast::DeclClass::syntactic) return std::nullopt;
  // The members of a class whose item is still being analysed (its declarators after the
  // brace ask for the class's completeness) see its head, which was declared first.
  if (u32 k = index(d.item); std::ranges::find(running_, k) != running_.end()) {
    if (ast::number_of(d.ord) == 0 && class_heads_.contains(k)) return class_heads_.at(k);
    return std::nullopt;
  }
  const ast::ItemSema& s = settle(index(d.item)).value;
  u32 n = ast::number_of(d.ord);
  if (n >= w_->ins.seqs.size(s.decls)) return std::nullopt;
  return completed_declaration(w_->ins.seqs.at(s.decls, n));
}

// ---------------------------------------------------------------- class_def

bool Program::valid_class_assertion(const Result<ast::ItemSema>& member) const {
  return w_->ins.ast.is<ast::StaticAssert>(member.value.tree) && sema::no_errors(member.diags);
}

// The members of the class item `item` from its member items' records, read by `sema_of`: the
// class's own, or a class template specialization's (#88).
Program::ClassContent Program::class_content(u32 item, const std::function<const ast::ItemSema&(u32)>& sema_of) {
  ClassContent out;
  std::vector<ast::MemberRec>& members = out.members;
  const items::Item& it = items_->items[item];
  std::vector<sema::FieldRec>& fields = out.fields;
  std::vector<sema::MemberDeclRec>& statics = out.statics;
  std::vector<sema::NestedType>& nested = out.nested;
  // [class.access.general]: the definition's class-key sets default access, including when
  // these declarations are replayed for a specialization.
  const auto key = class_definition_keys_.find(item);
  ast::Access access = key != class_definition_keys_.end() && key->second == lex::Tk::kw_class
                           ? ast::Access::private_ : ast::Access::public_;
  for (u32 m : it.members) {
    const items::Item& mi = items_->items[m];
    if (mi.kind == ItemKind::access_spec) {
      lex::Tk k = r_->tokens[mi.begin].kind;
      access = k == lex::Tk::kw_public ? ast::Access::public_ : k == lex::Tk::kw_protected ? ast::Access::protected_
                                                                                          : ast::Access::private_;
      continue;
    }
    const ast::ItemSema& ms = sema_of(m);
    if (r_->tokens[mi.declaration_begin()].kind == lex::Tk::kw_using) out.usings.push_back({m, access});
    bool inspect_field_layout = !out.unapplied_field_layout;
    // The default member initializers' values, by declaration ordinal.
    std::map<u32, ConstId> inits;
    if (ms.tree != ast::NodeId::none && w_->ins.ast.is<ast::DeclGroup>(ms.tree))
      for (ast::Child c : w_->ins.ast.children(w_->ins.ast.get<ast::DeclGroup>(ms.tree).declarators)) {
        auto dr = w_->ins.ast.get<ast::Declarator>(c.id);
        inits[dr.decl] = dr.value;
      }
    const auto unnamed = unnamed_bit_fields_.find(m);
    auto unnamed_before = [&](u32 ordinal) {
      if (unnamed == unnamed_bit_fields_.end()) return;
      for (sema::UnnamedBitFieldRec field : unnamed->second)
        if (field.before == ordinal) {
          field.before = u32(fields.size());
          out.unnamed_bit_fields.push_back(field);
        }
    };
    for (u32 i = 0; i < w_->ins.seqs.size(ms.decls); ++i) {
      unnamed_before(i);
      const auto& names = items_->items[m].names;
      if (i < names.size() && names[i].member_elaborated_candidate) continue;
      ast::DeclSema d = w_->ins.seqs.at(ms.decls, i);
      // A partial specialization of a member template is no member of its own: lookup does not
      // find it ([temp.spec.partial.general]/7), and its template's specializations use it.
      if (d.entity == EntityId::none || scoped_enumerator(d) || (d.flags & sema::decl_flag::partial)) continue;
      // A friend declaration names a function or class that is not a member ([class.friend]/1).
      if (d.flags & sema::decl_flag::friend_) {
        if (std::ranges::find(out.friends, d.entity) == out.friends.end()) out.friends.push_back(d.entity);
        if (ordinary_friend_items_.contains(m) || templated_friend_items_.contains(m) || befriended_template_items_.contains(m))
          out.adl_friends.push_back({{id(m), ast::make_decl_ord(ast::DeclClass::syntactic, i)}, d.entity, ast::Access::none});
        continue;
      }
      members.push_back({{id(m), ast::make_decl_ord(ast::DeclClass::syntactic, i)}, d.entity, access});
      if (d.kind == ast::DeclKind::data_member) {
        if (inspect_field_layout) {
          const bool applied_overlap = std::ranges::any_of(w_->ins.seqs.elements(ms.decls), [&](const ast::DeclSema& declaration) {
            return member_has_overlap(w_->ins, declaration);
          });
          out.unapplied_field_layout = layout_attribute(*r_, mi.begin, mi.end, LayoutAttributes::affecting_layout,
                                                        applied_alignment_specifiers(m), {}, applied_overlap);
          inspect_field_layout = false;
        }
        fields.push_back({w_->entities.rec(d.entity).name, d.type, d.entity, inits.contains(i) ? inits[i] : ConstId::none,
                        dmis_.contains(std::to_underlying(d.entity)), d.bit_width, d.is_mutable, member_has_overlap(w_->ins, d),
                        d.field_alignment, d.written_field_alignment, d.wide_bit_width});
      } else if ((d.kind == ast::DeclKind::type_alias || d.kind == ast::DeclKind::class_) &&
                 (d.flags & sema::decl_flag::template_))
        out.alias_templates.push_back({w_->entities.rec(d.entity).name, d.type, d.entity});
      else if (d.kind == ast::DeclKind::enum_ || d.kind == ast::DeclKind::type_alias)
        nested.push_back({w_->entities.rec(d.entity).name, d.type, d.entity});
      // A member class ([class.nest]), once however often it is declared. An unnamed class is
      // reached through its declarators only.
      else if (d.kind == ast::DeclKind::class_ && !w_->entities.rec(d.entity).typedef_class_name &&
               !w_->ins.names.spelling(w_->entities.rec(d.entity).name).empty() &&
               !std::ranges::contains(nested, d.entity, &sema::NestedType::entity))
        nested.push_back({w_->entities.rec(d.entity).name, d.type, d.entity});
      else if (d.kind == ast::DeclKind::function || d.kind == ast::DeclKind::variable) {
        member_decls_[std::to_underlying(d.entity)] = {id(m), ast::make_decl_ord(ast::DeclClass::syntactic, i)};
        std::vector<NodeId> defaults;
        for (const ast::ParamSema& p : w_->ins.seqs.elements(d.params)) defaults.push_back(p.default_arg);
        if (std::ranges::all_of(defaults, [](NodeId n) { return n == NodeId::none; })) defaults.clear();
        statics.push_back({w_->entities.rec(d.entity).name, d.entity, d.type, d.kind == ast::DeclKind::function,
                           (d.flags & sema::decl_flag::static_) != 0, (d.flags & sema::decl_flag::constructor) != 0,
                           (d.flags & sema::decl_flag::destructor) != 0, (d.flags & sema::decl_flag::deleted) != 0,
                           (d.flags & sema::decl_flag::template_) != 0, {}, std::move(defaults)});
        statics.back().is_virtual = d.is_virtual;
        statics.back().is_explicit = d.is_explicit;
        statics.back().is_final = d.is_final;
        statics.back().is_pure = d.is_pure;
        statics.back().is_consteval = (d.flags & sema::decl_flag::consteval_) != 0;
        statics.back().explicit_object = d.explicit_object;
        if (!(d.flags & sema::decl_flag::template_)) statics.back().constraints = d.constraints;
        statics.back().constrained = d.constraint != NodeId::none || d.constraints != ast::ConstId::none;
        if (auto overridden = overridden_virtuals_.find(d.entity); overridden != overridden_virtuals_.end())
          statics.back().overridden_virtual = overridden->second;
        if (defaulted_member_definition(m, d)) {
          if (w_->ins.names.spelling(statics.back().name) == "operator=") statics.back().explicit_defaulted_assignment = true;
          // Until the class is complete (`defaulted_constructors`).
          else if (statics.back().is_ctor) statics.back().defaulted = sema::CopyState::unsupported;
        }
      }
    }
    unnamed_before(w_->ins.seqs.size(ms.decls));
  }
  return out;
}

bool Program::equivalent_heads(EntityId own, EntityId base) {
  const auto a = declaration(own, end());
  const auto b = declaration(base, end());
  if (!a || !b) return false;
  const auto x = w_->ins.seqs.elements(a->template_params);
  const auto y = w_->ins.seqs.elements(b->template_params);
  // Parameters at different depths name different types, so their signatures never compare
  // equal here: a member template of a class template and one of an ordinary base (#1437).
  return std::ranges::equal(x, y, [&](const ast::TemplateParamSema& p, const ast::TemplateParamSema& q) {
    return p.kind == q.kind && p.pack == q.pack && p.depth == q.depth &&
           (p.kind != ast::TemplateArgKind::value || w_->types.canonical(p.type) == w_->types.canonical(q.type)) &&
           w_->ins.seqs.size(p.params) == 0 && w_->ins.seqs.size(q.params) == 0;
  });
}

bool Program::corresponding_signatures(QualType own, QualType base) const {
  const sema::TypeRec a = w_->types.rec(own);
  const sema::TypeRec b = w_->types.rec(base);
  return a.fn_cv == b.fn_cv && a.fn_ref == b.fn_ref && a.variadic == b.variadic &&
         std::ranges::equal(a.params, b.params, {}, [&](QualType t) { return w_->types.canonical(t); },
                            [&](QualType t) { return w_->types.canonical(t); });
}

void Program::introduce_members(EntityId cls, sema::ClassRec& rec, std::span<const std::pair<u32, ast::Access>> usings) {
  // [namespace.udecl]/11: the same name, parameter-type-list, cv-qualification and ref-qualifier
  // (and for a template, a template's head: the same kind of member, approximated by its type).
  // Conversion functions share one name: theirs is the conversion type.
  const auto corresponds = [&](const sema::MemberDeclRec& own, const sema::MemberDeclRec& base) {
    if (own.name != base.name || !own.is_function || own.is_ctor || own.is_dtor || own.is_template != base.is_template ||
        !own.head.empty() || !base.head.empty() || own.constrained || base.constrained)
      return false;
    if (w_->ins.names.spelling(own.name) == lex::conversion_function_name &&
        w_->types.canonical(w_->types.rec(own.type).inner) != w_->types.canonical(w_->types.rec(base.type).inner))
      return false;
    if (own.is_template && !equivalent_heads(own.entity, base.entity)) return false;
    return corresponding_signatures(own.type, base.type);
  };
  const auto conflicts = [&](NameId name) {
    if (std::ranges::contains(rec.fields, name, &sema::FieldRec::name)) return true;
    if (std::ranges::any_of(rec.members, [&](const sema::MemberDeclRec& m) {
          return m.name == name && !m.is_function;
        }))
      return true;
    if (std::ranges::contains(rec.alias_templates, name, &sema::NestedType::name) ||
        std::ranges::contains(rec.using_members, name, &sema::ClassRec::UsingMember::name))
      return true;
    for (const sema::NestedType& nt : rec.types) {
      if (nt.name == name) {
        const auto kind = w_->entities.rec(nt.entity).kind;
        if (kind != sema::EntityKind::class_ && kind != sema::EntityKind::enum_) return true;
      }
      if (w_->types.is_enum(nt.type) && w_->types.enum_of(nt.type) == nt.entity) {
        if (const sema::EnumRec* er = classes_.find_enum(nt.entity);
            er && !er->scoped && std::ranges::contains(er->enumerators, name, &sema::EnumeratorRec::name))
          return true;
      }
    }
    return false;
  };
  for (const auto& [m, access] : usings) {
    if (const auto inherits = member_inheriting_ctors_.find({m, std::to_underlying(cls)}); inherits != member_inheriting_ctors_.end())
      for (const EntityId base : inherits->second)
        if (!std::ranges::contains(rec.inheriting_bases, base)) rec.inheriting_bases.push_back(base);
    if (const auto e = member_using_enums_.find({m, std::to_underlying(cls)}); e != member_using_enums_.end()) {
      if (std::ranges::contains(rec.using_enums, e->second)) continue;
      const sema::EnumRec* er = classes_.find_enum(e->second);
      if (!er) continue;
      // [basic.scope.scope]/4, [namespace.udecl]/10: an enumerator conflicts with a member or an
      // earlier using-enum-declaration's enumerator of the same name.
      const auto enumerator_conflicts = [&](NameId name) {
        if (conflicts(name) || std::ranges::contains(rec.members, name, &sema::MemberDeclRec::name)) return true;
        return std::ranges::any_of(rec.using_enums, [&](EntityId other) {
          const sema::EnumRec* o = classes_.find_enum(other);
          return o && std::ranges::contains(o->enumerators, name, &sema::EnumeratorRec::name);
        });
      };
      bool ok = true;
      for (const sema::EnumeratorRec& value : er->enumerators)
        if (enumerator_conflicts(value.name)) {
          engine::Diagnostic d{engine::Loc{std::to_underlying(id(m)), 0}, sema::diag_id(sema::Diag::conflicting_declaration),
                               {{std::to_underlying(value.name), w_->ins.names.fp(value.name)}}};
          if (!std::ranges::contains(end_diags_, d)) end_diags_.push_back(std::move(d));
          ok = false;
        }
      if (!ok) continue;
      rec.using_enums.push_back(e->second);
      // [namespace.udecl]/16: the enumerators found through the class have the declaration's
      // access, checked as the enumeration's (`check_access` on `Found::nested_type`). A member
      // enumeration keeps its own.
      if (w_->entities.rec(e->second).scope != cls) rec.access.push_back({e->second, access});
      continue;
    }
    if (const auto values = member_using_values_.find({m, std::to_underlying(cls)}); values != member_using_values_.end())
      for (const UsingValue& v : values->second) {
        // [namespace.udecl]/10, [basic.scope.scope]/4: a member of the class, or a declaration
        // another using-declarator names, of the same name conflicts with it.
        if (conflicts(v.name) || std::ranges::contains(rec.introduced, v.name, &sema::MemberDeclRec::name) ||
            std::ranges::any_of(rec.members, [&](const sema::MemberDeclRec& own) { return own.name == v.name && !own.is_ctor && !own.is_dtor; })) {
          u32 offset = 0;
          for (const items::DeclName& n : items_->items[m].names)
            if (n.name == w_->ins.names.spelling(v.name)) offset = n.offset;
          engine::Diagnostic d{engine::Loc{std::to_underlying(id(m)), offset}, sema::diag_id(sema::Diag::conflicting_declaration),
                               {{std::to_underlying(v.name), w_->ins.names.fp(v.name)}}};
          if (!std::ranges::contains(end_diags_, d)) end_diags_.push_back(std::move(d));
          continue;
        }
        rec.using_members.push_back({v.name, v.base});
        rec.access.push_back({v.accessed, access});
      }
    const auto found = member_usings_.find({m, std::to_underlying(cls)});
    if (found == member_usings_.end()) continue;
    std::set<u32> conflicted;
    for (const sema::MemberDeclRec& f : found->second) {
      // [basic.scope.scope]/4: a data member, member alias/template, or enumerator conflicts;
      // a nested class or enumeration tag may share a name with an introduced base function.
      if (conflicts(f.name)) {
        if (conflicted.insert(std::to_underlying(f.name)).second) {
          u32 offset = 0;
          for (const items::DeclName& n : items_->items[m].names)
            if (n.name == w_->ins.names.spelling(f.name)) offset = n.offset;
          engine::Diagnostic d{engine::Loc{std::to_underlying(id(m)), offset}, sema::diag_id(sema::Diag::conflicting_declaration),
                               {{std::to_underlying(f.name), w_->ins.names.fp(f.name)}}};
          if (!std::ranges::contains(end_diags_, d)) end_diags_.push_back(std::move(d));
        }
        continue;
      }
      if (std::ranges::contains(rec.introduced, f.entity, &sema::MemberDeclRec::entity) ||
          std::ranges::any_of(rec.members, [&](const sema::MemberDeclRec& own) { return corresponds(own, f); }))
        continue;
      rec.introduced.push_back(f);
      rec.access.push_back({f.entity, access});
    }
  }
}

sema::PeerVirtualLayout Program::peer_virtual_layout(u32 item, EntityId cls, const sema::ClassRec& rec,
                                                   std::span<const ast::MemberRec> members) {
  using enum sema::PeerVirtualLayout;
  const auto& head = items_->items[item];
  const auto& entity = w_->entities.rec(cls);
  if (head.template_depth || head.specialization || in_class(item) || unnamed(ns_of(item)) ||
      entity.templ != EntityId::none || rec.union_ || !rec.types.empty()) return none;
  const bool derived = !rec.bases.empty();
  const auto has_attributes = [&](u32 begin, u32 end) { return layout_attribute(*r_, begin, end, LayoutAttributes::any); };
  if (layout_may_be_packed(*r_, head.begin, head.brace_end) || has_attributes(head.begin, head.brace_begin) ||
      has_attributes(head.brace_end, head.end)) return none;
  const auto written_member = [&](EntityId f) -> std::optional<ast::DeclSema> {
    const auto decl = member_decl(f);
    if (!decl) return std::nullopt;
    const auto& source = items_->items[index(decl->item)];
    if (derived && has_attributes(source.begin, source.end)) return std::nullopt;
    return decl_sema(*decl);
  };
  if (derived) {
    const auto key = r_->tokens[head.declaration_begin()].kind;
    if ((key != lex::Tk::kw_struct && key != lex::Tk::kw_class) || entity.linkage != ast::Linkage::external ||
        !rec.friends.empty() || !sema::native_virtual_derived_declarations(rec, classes_, w_->types, written_member))
      return none;
    if (std::ranges::any_of(head.members, [&](u32 m) {
          const auto& source = items_->items[m];
          return has_attributes(source.begin, source.end) ||
                 r_->tokens[source.declaration_begin()].kind == lex::Tk::kw_using ||
                 std::ranges::any_of(source.names, [](const items::DeclName& name) {
                   return (name.flags & items::name_flag::type) != 0;
                 });
        })) return none;
  } else if (!sema::native_virtual_root_declarations(rec, w_->types, written_member)) {
    return none;
  }
  // A forward declaration can carry attributes that the ordinary parser does not apply.
  const auto declarations = decls_.find(std::to_underlying(cls));
  if (declarations != decls_.end() && std::ranges::any_of(declarations->second, [&](const auto& decl) {
        const auto& prior = items_->items[decl.first];
        return decl.first < item && has_attributes(prior.begin, prior.end);
      })) return none;
  auto decl = members.begin();
  u32 previous = items::none;
  for (const sema::FieldRec& field : rec.fields) {
    const auto type = w_->types.builtin_of(field.type);
    if (field.bit_width || !type || !ast::is_integral(*type) || !w_->target.has(*type) || w_->target[*type].size > 8)
      return none;
    decl = std::ranges::find(decl, members.end(), field.entity, &ast::MemberRec::entity);
    if (decl == members.end()) return none;
    const u32 source_item = index(decl->decl.item);
    ++decl;
    if (source_item == previous) continue;
    previous = source_item;
    const auto& source = items_->items[source_item];
    if (source.names.empty() || has_attributes(source.begin, source.end)) return none;
    // An alias can carry a GNU alignment or mode attribute that sema erases. Use only builtin
    // scalar specifiers written directly in the member declaration for the initial layout slice.
    const auto specifiers = std::span(r_->tokens).subspan(source.begin, source.names.front().offset);
    if (!std::ranges::all_of(specifiers, [](const lex::Tok& token) {
      using enum lex::Tk;
      return Parser::simple_type_keyword(token.kind) || token.kind == kw_const || token.kind == kw_volatile ||
             token.kind == kw_mutable;
    })) return none;
  }
  return derived ? primary_base : root;
}

// These implicit constructors have no observable work before installing the derived vptr.
// Read the directly written declarations as canonical types can erase ABI-changing attributes.
EntityId Program::peer_automatic_primary_base(u32 item, EntityId cls, const sema::ClassRec& rec,
                                              std::span<const ast::MemberRec> members) {
  using enum lex::Tk;
  if (rec.bases.size() != 1 || rec.fields.size() != 1 || rec.is_abstract()) return EntityId::none;
  const auto& edge = rec.bases.front();
  if (edge.access != ast::Access::public_ || edge.dependent_in_pattern) return EntityId::none;
  const auto* base = classes_.find(edge.cls);
  const auto definition = class_items_.find(std::to_underlying(edge.cls));
  if (!base || !base->defined || !base->is_abstract() || !base->bases.empty() || !base->fields.empty() ||
      definition == class_items_.end()) return EntityId::none;

  const auto tokens = [&](u32 begin, u32 end) { return std::span(r_->tokens).subspan(begin, end - begin); };
  const auto names = [&](lex::Tok token, EntityId entity) {
    return token.kind == identifier && r_->name(token) == w_->ins.names.spelling(w_->entities.rec(entity).name);
  };
  const auto ordinary_class = [&](u32 index, EntityId entity, const sema::ClassRec& record,
                                  std::ptrdiff_t written_members) {
    const auto& head = items_->items[index];
    const auto& owner = w_->entities.rec(entity);
    return sema::native_virtual_class(record) && record.destructor_usable && !record.default_deleted &&
           !record.union_ && !record.closure && !record.unapplied_layout && !record.has_explicit_alignment() &&
           record.types.empty() && record.friends.empty() && owner.linkage == ast::Linkage::external &&
           owner.templ == EntityId::none && is_namespace(owner.scope) && !unnamed(namespace_path(owner.scope)) &&
           !head.template_depth && !head.specialization && !in_class(index) &&
           !layout_attribute(*r_, head.brace_end, head.end, LayoutAttributes::any) &&
           std::ranges::count_if(head.members, [&](u32 member) {
             return items_->items[member].kind != ItemKind::access_spec;
           }) == written_members;
  };
  const u32 base_item = definition->second;
  if (!ordinary_class(item, cls, rec, 2) || !ordinary_class(base_item, edge.cls, *base, 1)) return EntityId::none;

  const auto class_key = [](lex::Tk k) { return k == kw_struct || k == kw_class; };
  const auto& base_source = items_->items[base_item];
  const auto base_head = tokens(base_source.declaration_begin(), base_source.brace_begin);
  if (base_head.size() != 2 || !class_key(base_head[0].kind) || !names(base_head[1], edge.cls)) return EntityId::none;
  const auto& derived_source = items_->items[item];
  const auto head = tokens(derived_source.declaration_begin(), derived_source.brace_begin);
  if ((head.size() != 4 && head.size() != 5) || !class_key(head[0].kind) || !names(head[1], cls) ||
      head[2].kind != colon || (head.size() == 5 && head[3].kind != kw_public) || !names(head.back(), edge.cls))
    return EntityId::none;
  const auto visible = visible_decls(r_->name(head.back()), item, /*self=*/false);
  if (visible.empty() || !std::ranges::all_of(visible, [&](DeclId id) {
        const auto decl = decl_sema(id);
        return decl && decl->kind == ast::DeclKind::class_ && decl->entity == edge.cls;
      })) return EntityId::none;

  const auto& field = rec.fields.front();
  if (rec.access_of(field.entity) != ast::Access::public_ || field.dmi || field.init != ConstId::none ||
      field.bit_width || field.no_unique_address || w_->types.builtin_of(field.type) != sema::Builtin::int_)
    return EntityId::none;
  const auto member = std::ranges::find(members, field.entity, &ast::MemberRec::entity);
  if (member == members.end()) return EntityId::none;
  const auto& field_source = items_->items[index(member->decl.item)];
  const auto field_tokens = tokens(field_source.begin, field_source.end);
  if (field_tokens.size() != 3 || field_tokens[0].kind != kw_int || !names(field_tokens[1], field.entity) ||
      field_tokens[2].kind != semi) return EntityId::none;

  const auto slot = [&](u32 owner, const sema::ClassRec& record, bool pure) -> const sema::MemberDeclRec* {
    const auto m = std::ranges::find(record.members, true, &sema::MemberDeclRec::is_virtual);
    if (m == record.members.end() || m->is_pure != pure || record.access_of(m->entity) != ast::Access::public_ ||
        std::ranges::find(std::next(m), record.members.end(), true, &sema::MemberDeclRec::is_virtual) != record.members.end())
      return nullptr;
    const auto decl = member_decl(m->entity);
    if (!decl) return nullptr;
    const auto& source = items_->items[index(decl->item)];
    if (source.parent != owner || source.kind != ItemKind::declaration) return nullptr;
    auto written = tokens(source.begin, source.end);
    if (pure) {
      if (written.empty() || written.front().kind != kw_virtual) return nullptr;
      written = written.subspan(1);
    }
    if (written.size() != (pure ? 7u : 6u) || written[0].kind != kw_int || !names(written[1], m->entity) ||
        written[2].kind != l_paren || written[3].kind != r_paren || written.back().kind != semi) return nullptr;
    if (pure ? written[4].kind != equal || written[5].kind != int_lit || r_->spelling(written[5]) != "0"
             : written[4].kind != identifier || r_->name(written[4]) != "override") return nullptr;
    return &*m;
  };
  const auto* pure = slot(base_item, *base, true);
  const auto* override = slot(item, rec, false);
  return pure && override && override->overridden_virtual == pure->entity ? edge.cls : EntityId::none;
}

bool Program::has_unapplied_class_layout(u32 item, const ClassContent& content) const {
  const auto& source = items_->items[item];
  return content.unapplied_field_layout || layout_may_be_packed(*r_, source.begin, source.brace_end) ||
         record_layout_attribute(*r_, source, applied_alignment_specifiers(item));
}

// A namespace attribute can set visibility on otherwise unannotated declarations.
bool Program::in_attributed_namespace(u32 item) const {
  const auto& source = items_->items;
  for (u32 parent = source[item].parent; parent != items::none; parent = source[parent].parent) {
    const auto& scope = source[parent];
    if (scope.kind == ItemKind::namespace_def &&
        layout_attribute(*r_, scope.begin, scope.brace_begin, LayoutAttributes::any)) return true;
  }
  return false;
}

// The supported class parameters have default-visible ABI names. The ordinary class
// records erase most GNU attributes, so reject declarations with unapplied attributes.
bool Program::plain_class_template_type(EntityId cls) const {
  if (r_->first_visibility_pragma || r_->has_clang_attribute_pragma) return false;
  const auto attributed = [&](u32 index) {
    const auto& item = items_->items[index];
    const bool definition = item.kind == ItemKind::class_def;
    return in_attributed_namespace(index) ||
           layout_attribute(*r_, item.begin, definition ? item.brace_begin : item.end,
                            LayoutAttributes::any, applied_alignment_specifiers(index)) ||
           (definition && layout_attribute(*r_, item.brace_end, item.end, LayoutAttributes::any));
  };
  for (EntityId e = cls; e != EntityId::none && !is_namespace(e); e = w_->entities.rec(e).scope) {
    const auto definition = class_items_.find(std::to_underlying(e));
    if (definition == class_items_.end() || attributed(definition->second)) return false;
    const auto decls = decls_.find(std::to_underlying(e));
    if (decls != decls_.end() && std::ranges::any_of(decls->second, [&](const auto& d) { return attributed(d.first); }))
      return false;
  }
  return true;
}

bool Program::plain_class_template_function(EntityId pattern, u32 definition) const {
  if (r_->first_visibility_pragma || r_->has_clang_attribute_pragma) return false;
  const auto attributed = [&](u32 index) {
    const auto& all = items_->items;
    const auto& item = all[index];
    if (in_attributed_namespace(index) ||
        layout_attribute(*r_, item.begin, item.has_body() ? item.body_begin : item.end, LayoutAttributes::any))
      return true;
    for (u32 parent = item.parent; parent != items::none; parent = all[parent].parent)
      if (all[parent].kind == ItemKind::class_def &&
          layout_attribute(*r_, all[parent].begin, all[parent].brace_begin,
                           LayoutAttributes::any, applied_alignment_specifiers(parent)))
        return true;
    return false;
  };
  if (attributed(definition)) return false;
  const auto decls = decls_.find(std::to_underlying(pattern));
  return decls == decls_.end() ||
         std::ranges::none_of(decls->second, [&](const auto& d) { return attributed(d.first); });
}

// A declaration can change a class's RTTI binding or representation even if the class
// definition itself is unannotated.
bool Program::class_rtti_declaration_has_unapplied_abi(EntityId cls, u32 k, bool friend_declaration) const {
  const auto& item = items_->items[k];
  const bool definition = item.kind == ItemKind::class_def;
  const u32 head_end = definition ? item.brace_begin : item.end;
  // A friend that introduces a class records its namespace attributes in
  // introduce_namespace_class. A friend that only names a known class does not inherit them.
  return r_->first_visibility_pragma || r_->has_clang_attribute_pragma ||
         has_unapplied_declaration_attributes(cls) || (!friend_declaration && in_attributed_namespace(k)) ||
         layout_attribute(*r_, item.begin, head_end, LayoutAttributes::any) ||
         (definition && layout_attribute(*r_, item.brace_end, item.end, LayoutAttributes::any));
}

// The class, including earlier declarations and later friends of its slots, must use the
// ordinary default-visible ABI for an external table reference.
bool Program::peer_root_vtable_visible(EntityId cls) const {
  if (r_->first_visibility_pragma || has_unapplied_declaration_attributes(cls)) return false;
  const auto declarations = decls_.find(std::to_underlying(cls));
  if (declarations == decls_.end() || std::ranges::any_of(declarations->second, [&](const auto& d) {
        const auto& item = items_->items[d.first];
        const u32 end = item.kind == ItemKind::class_def ? item.brace_begin : item.end;
        return in_attributed_namespace(d.first) || layout_attribute(*r_, item.begin, end, LayoutAttributes::any);
      })) return false;
  for (const auto& member : classes_.rec(cls).members) {
    if (!member.is_virtual) continue;
    const auto decl = member_decl(member.entity);
    if (!decl || has_unapplied_declaration_attributes(member.entity)) return false;
    const auto& item = items_->items[index(decl->item)];
    if (layout_attribute(*r_, item.begin, item.end, LayoutAttributes::any)) return false;
  }
  return true;
}

bool Program::class_rtti_default_visible(EntityId cls) const {
  if (r_->first_visibility_pragma || r_->has_clang_attribute_pragma || has_unapplied_declaration_attributes(cls))
    return false;
  const auto declarations = decls_.find(std::to_underlying(cls));
  return declarations != decls_.end() && std::ranges::none_of(declarations->second, [&](const auto& d) {
    const auto& item = items_->items[d.first];
    const u32 end = item.kind == ItemKind::class_def ? item.brace_begin : item.end;
    return layout_attribute(*r_, item.begin, end, LayoutAttributes::any);
  });
}

std::optional<EntityId> Program::automatic_derived_vtable_key(EntityId cls) const {
  if (r_->has_clang_attribute_pragma) return std::nullopt;
  const EntityId base = classes_.rec(cls).peer_automatic_primary_base;
  if (base == EntityId::none || !peer_root_vtable_visible(cls) || !peer_root_vtable_visible(base)) return std::nullopt;
  // The class certificate identifies one direct slot on each class. The pure base must
  // still have only its declaration; a definition can belong only to the derived override.
  const auto slot = [&](EntityId owner) {
    const auto& members = classes_.rec(owner).members;
    return std::ranges::find(members, true, &sema::MemberDeclRec::is_virtual)->entity;
  };
  const auto pure = decls_.find(std::to_underlying(slot(base)));
  const EntityId key = slot(cls);
  const auto derived = decls_.find(std::to_underlying(key));
  if (pure == decls_.end() || pure->second.size() != 1 ||
      (pure->second.front().second.flags & sema::decl_flag::definition) || derived == decls_.end()) return std::nullopt;

  const auto& declarations = derived->second;
  const auto definition = std::ranges::find_if(declarations, [](const auto& d) {
    return d.second.flags & sema::decl_flag::definition;
  });
  if (definition == declarations.end())
    return declarations.size() == 1 ? std::optional(EntityId::none) : std::nullopt;
  const auto declared = member_decl(key);
  constexpr u16 excluded = sema::decl_flag::inline_ | sema::decl_flag::deleted | sema::decl_flag::lang_c;
  if (declarations.size() != 2 || !declared || definition->first == index(declared->item) ||
      !definition->second.is_virtual || (definition->second.flags & excluded) ||
      in_attributed_namespace(definition->first) ||
      !asm_label(key).empty()) return std::nullopt;
  return key;
}

Program::TypedCastRtti Program::peer_typed_dynamic_cast(EntityId source, EntityId target) const {
  using sema::PeerVirtualLayout;
  const auto* base = classes_.find(source);
  const auto* derived = classes_.find(target);
  if (!w_->target.supports(ast::NativeOperation::peer_typed_dynamic_cast) || !base || !derived ||
      r_->has_clang_attribute_pragma)
    return TypedCastRtti::unsupported;
  // The automatic-primary-base certificate covers the pure base, the public edge and the
  // directly declared override. A complete-unit check must still leave the key to a peer.
  if (derived->peer_automatic_primary_base == source) {
    const auto key = automatic_derived_vtable_key(target);
    return key && *key == EntityId::none ? TypedCastRtti::keyless_base : TypedCastRtti::unsupported;
  }
  // The primary-base profile establishes public nonvirtual inheritance at offset zero.
  if (base->peer_virtual_layout != PeerVirtualLayout::root ||
      derived->peer_virtual_layout != PeerVirtualLayout::primary_base || derived->bases.size() != 1 ||
      derived->bases.front().cls != source)
    return TypedCastRtti::unsupported;
  const auto base_key = sema::borrowed_dynamic_cast_key(*base, w_->types);
  const auto derived_key = sema::borrowed_dynamic_cast_key(*derived, w_->types);
  if (base_key == EntityId::none || derived_key == EntityId::none) return TypedCastRtti::unsupported;
  const auto override = std::ranges::find(derived->members, derived_key, &sema::MemberDeclRec::entity);
  if (override->overridden_virtual != base_key) return TypedCastRtti::unsupported;

  const auto peer_owned = [&](EntityId cls, const sema::ClassRec& record, EntityId key) {
    const auto& owner = w_->entities.rec(cls);
    if (!record.defined || record.has_explicit_alignment() || class_layout_uncertain(cls, record, end()) ||
        owner.linkage != ast::Linkage::external || owner.templ != EntityId::none ||
        !is_namespace(owner.scope) || unnamed(namespace_path(owner.scope)) ||
        w_->ins.names.spelling(owner.name).empty() || !peer_root_vtable_visible(cls) || !asm_label(key).empty())
      return false;
    // The only declaration of each key must be its declaration in the class.
    // This reads the final declaration set, including later definitions and qualified friends.
    const auto found = decls_.find(std::to_underlying(key));
    if (found == decls_.end() || found->second.size() != 1) return false;
    const auto& [item, decl] = found->second.front();
    constexpr u16 excluded = sema::decl_flag::definition | sema::decl_flag::inline_ |
                             sema::decl_flag::deleted | sema::decl_flag::template_;
    return !(decl.flags & excluded) && !decl.hidden_visibility &&
           items_->items[item].kind == ItemKind::declaration && !in_attributed_namespace(item);
  };
  return peer_owned(source, *base, base_key) && peer_owned(target, *derived, derived_key)
             ? TypedCastRtti::imported : TypedCastRtti::unsupported;
}

bool Program::peer_pure_dispatch(EntityId cls) const {
  using enum lex::Tk;
  const auto* record = classes_.find(cls);
  if (!record || !record->defined || !record->is_abstract() || !sema::native_virtual_class(*record) ||
      record->peer_virtual_layout != sema::PeerVirtualLayout::none ||
      record->union_ || record->closure || !record->bases.empty() || !record->fields.empty() ||
      !record->types.empty() || !record->friends.empty() || record->unapplied_layout || record->explicit_alignment)
    return false;
  const auto& owner = w_->entities.rec(cls);
  const auto definition = class_items_.find(std::to_underlying(cls));
  if (owner.linkage != ast::Linkage::external || owner.templ != EntityId::none ||
      !is_namespace(owner.scope) || unnamed(namespace_path(owner.scope)) ||
      w_->ins.names.spelling(owner.name).empty() || definition == class_items_.end()) return false;
  const auto& head = items_->items[definition->second];
  const auto key = r_->tokens[head.declaration_begin()].kind;
  if ((key != kw_struct && key != kw_class) || head.template_depth || head.specialization ||
      layout_attribute(*r_, head.brace_end, head.end, LayoutAttributes::any) || !peer_root_vtable_visible(cls)) return false;

  const auto integer = [&](QualType type) {
    const auto builtin = w_->types.builtin_of(type);
    return builtin == sema::Builtin::int_ || builtin == sema::Builtin::unsigned_int;
  };
  // Sema canonicalizes aliases and noexcept conditions and can erase ABI attributes. Read the
  // whole declaration to admit only a directly written fixed integer prototype.
  const auto plain_signature = [&](const items::Item& source, bool has_parameter) {
    const auto tokens = std::span(r_->tokens).subspan(source.begin, source.end - source.begin);
    std::size_t at = 0;
    const auto accept = [&](lex::Tk kind) {
      if (at == tokens.size() || tokens[at].kind != kind) return false;
      ++at;
      return true;
    };
    const auto written_int = [&] {
      if (accept(kw_signed) || accept(kw_unsigned)) {
        accept(kw_int);
        return true;
      }
      if (!accept(kw_int)) return false;
      if (!accept(kw_signed)) accept(kw_unsigned);
      return true;
    };
    if (!accept(kw_virtual) || !written_int() || !accept(identifier) || !accept(l_paren)) return false;
    if (has_parameter) {
      if (!written_int()) return false;
      accept(identifier);
    } else {
      accept(kw_void);
    }
    if (!accept(r_paren)) return false;
    accept(kw_const);
    return accept(kw_noexcept) && accept(equal) && accept(int_lit) && r_->spelling(tokens[at - 1]) == "0" &&
           accept(semi) && at == tokens.size();
  };

  unsigned slots = 0;
  for (const auto& member : record->members) {
    if (!member.is_virtual) {
      if (member.copy_assignment == sema::CopyAssignment::none || member.explicit_defaulted_assignment ||
          member_decl(member.entity)) return false;
      continue;
    }
    if (++slots > 2 || !member.is_pure || member.is_final || record->access_of(member.entity) != ast::Access::public_)
      return false;
    const auto& entity = w_->entities.rec(member.entity);
    const auto signature = w_->types.rec(member.type);
    if (entity.kind != sema::EntityKind::function || entity.scope != cls || entity.templ != EntityId::none ||
        entity.linkage != ast::Linkage::external || entity.lang != LangLinkage::cxx || !signature.fn_noexcept ||
        signature.variadic || signature.fn_ref != ast::RefQual::none || signature.params.size() > 1 ||
        (signature.fn_cv != sema::Cv::none && signature.fn_cv != sema::Cv::const_) ||
        !integer(signature.inner) || !std::ranges::all_of(signature.params, integer)) return false;
    // Rechecked after whole-unit analysis by native emission. A competing definition or an
    // ABI attribute on a qualified friend must not turn this into a direct entry or another ABI.
    const auto declarations = decls_.find(std::to_underlying(member.entity));
    if (declarations == decls_.end() || declarations->second.size() != 1) return false;
    const auto& [item, decl] = declarations->second.front();
    constexpr u16 excluded = sema::decl_flag::definition | sema::decl_flag::inline_ | sema::decl_flag::deleted |
                             sema::decl_flag::template_;
    const auto& source = items_->items[item];
    if ((decl.flags & excluded) || source.kind != ItemKind::declaration || source.parent != definition->second ||
        source.names.size() != 1 || !plain_signature(source, !signature.params.empty())) return false;
  }
  return slots != 0;
}

std::optional<EntityId> Program::peer_root_destructor_key(EntityId cls) const {
  using enum lex::Tk;
  if (r_->has_clang_attribute_pragma) return std::nullopt;
  const auto* record = classes_.find(cls);
  if (!record || !record->defined || record->dynamic ||
      !record->virtual_destructor || !record->destructor_noexcept.value_or(false) ||
      !record->destructor_usable || record->is_abstract() || record->union_ || record->closure ||
      !record->bases.empty() || !record->fields.empty() || !record->types.empty() || !record->friends.empty() ||
      record->unapplied_layout || record->explicit_alignment) return std::nullopt;

  const auto& owner = w_->entities.rec(cls);
  const auto definition = class_items_.find(std::to_underlying(cls));
  if (owner.linkage != ast::Linkage::external || owner.templ != EntityId::none ||
      !is_namespace(owner.scope) || unnamed(namespace_path(owner.scope)) ||
      w_->ins.names.spelling(owner.name).empty() || definition == class_items_.end()) return std::nullopt;
  const auto& head = items_->items[definition->second];
  const auto class_key = r_->tokens[head.declaration_begin()].kind;
  if ((class_key != kw_struct && class_key != kw_class) || head.template_depth || head.specialization ||
      layout_may_be_packed(*r_, head.begin, head.brace_end) ||
      layout_attribute(*r_, head.brace_end, head.end, LayoutAttributes::any) ||
      !peer_root_vtable_visible(cls)) return std::nullopt;

  // The two directly written public declarations fix the key and the ordinary root ABI.
  // Reading the tokens avoids accepting an erased annotation, alias or exception condition.
  constexpr std::array key_tokens{kw_virtual, kw_int, identifier, l_paren, r_paren, kw_noexcept, semi};
  constexpr std::array destructor_tokens{kw_virtual, tilde, identifier, l_paren, r_paren, kw_noexcept, semi};
  EntityId key = EntityId::none;
  EntityId destructor = EntityId::none;
  for (u32 item : head.members) {
    const auto& source = items_->items[item];
    if (source.kind == ItemKind::access_spec) continue;
    if (source.kind != ItemKind::declaration || source.names.size() != 1 || destructor != EntityId::none)
      return std::nullopt;
    const auto decl = std::ranges::find_if(record->members, [&](const sema::MemberDeclRec& member) {
      const auto written = member_decl(member.entity);
      return written && index(written->item) == item;
    });
    const bool is_destructor = key != EntityId::none;
    if (decl == record->members.end() || !decl->is_virtual || decl->is_dtor != is_destructor ||
        record->access_of(decl->entity) != ast::Access::public_ || !asm_label(decl->entity).empty()) return std::nullopt;
    const auto tokens = std::span(r_->tokens).subspan(source.begin, source.end - source.begin);
    if (!std::ranges::equal(tokens, is_destructor ? destructor_tokens : key_tokens, std::ranges::equal_to{}, &lex::Tok::kind))
      return std::nullopt;
    if (is_destructor) destructor = decl->entity;
    else key = decl->entity;
  }
  if (key == EntityId::none || destructor != record->destructor) return std::nullopt;
  return key;
}

bool Program::peer_root_destructor_producer(EntityId cls) const {
  const auto key = peer_root_destructor_key(cls);
  if (!key) return false;
  const auto destructor = classes_.rec(cls).destructor;
  const auto def = definitions_.find(std::to_underlying(destructor));
  const auto key_declarations = decls_.find(std::to_underlying(*key));
  const auto destructor_declarations = decls_.find(std::to_underlying(destructor));
  return def != definitions_.end() && in_global_scope(def->second) &&
         key_declarations != decls_.end() && key_declarations->second.size() == 1 &&
         destructor_declarations != decls_.end() && destructor_declarations->second.size() == 2;
}

// Itanium C++ ABI §2.4–2.5 for a polymorphic class whose bases are nonvirtual, each polymorphic
// one dynamic: its vptr is at offset zero, its own or its first dynamic base's, which is primary
// (#309); the other dynamic bases' subobjects have secondary tables (#1154). A class template's
// specializations are dynamic classes, its pattern is not (#1153). Local classes, internal
// linkage and virtual bases (#1780) are follow-ups.
std::optional<sema::DynamicClass> Program::dynamic_class(u32 item, EntityId cls, const sema::ClassRec& rec,
                                                        std::span<const ast::MemberRec> members,
                                                        std::vector<engine::Diagnostic>* diags) {
  const auto& head = items_->items[item];
  const auto& entity = w_->entities.rec(cls);
  // A class in an unnamed namespace is TU-local ([basic.link]): its table needs local symbols (#1155).
  if (w_->types.is_dependent(w_->types.class_type(cls)) || rec.union_ || rec.closure || rec.unapplied_layout || entity.linkage != ast::Linkage::external || unnamed(ns_of(item)))
    return std::nullopt;
  // A class with virtual bases needs their layout (#1780).
  if (std::ranges::any_of(rec.bases, &sema::BaseRec::virtual_) && !rec.vbase_layout) return std::nullopt;
  for (EntityId scope = entity.scope; !is_namespace(scope); scope = w_->entities.rec(scope).scope) {
    const auto& owner = w_->entities.rec(scope);
    if (owner.kind != sema::EntityKind::class_ || owner.templ != EntityId::none) return std::nullopt;
  }
  // Sema does not carry an alignment attribute through `decltype` of a variable declared with an
  // attributed alias, so such a field's layout is not known here (#1167).
  // Only the declaration's specifiers, before its first declarator, are inspected; an alias
  // declared elsewhere is #1167's.
  for (const sema::FieldRec& field : rec.fields) {
    const auto member = std::ranges::find(members, field.entity, &ast::MemberRec::entity);
    if (member == members.end()) continue;
    const auto& source = items_->items[index(member->decl.item)];
    const u32 specifiers = source.names.empty() ? source.end - source.begin : source.names.front().offset;
    const auto written = std::span(r_->tokens).subspan(source.begin, specifiers);
    if (std::ranges::contains(written, lex::Tk::kw_decltype, &lex::Tok::kind) ||
        std::ranges::contains(written, lex::Tk::kw___typeof, &lex::Tok::kind))
      return std::nullopt;
  }
  sema::DynamicClass out;
  // Itanium §2.4 II.3: prefer the first nonvirtual dynamic base. The layout identifies
  // a nearly empty virtual primary when there is no nonvirtual primary.
  for (u32 i = 0; i < rec.bases.size(); ++i) {
    const sema::ClassRec* base = classes_.find(rec.bases[i].cls);
    if (!base) return std::nullopt;
    if (!base->polymorphic && !base->vbase_layout) continue;
    if (base->polymorphic && !base->dynamic) return std::nullopt;
    if (out.primary_base || rec.bases[i].virtual_) continue;
    if (base->dynamic) out.slots = base->dynamic->slots;
    out.primary_base = true;
    out.primary = i;
  }
  if (rec.vbase_layout && rec.vbase_layout->primary_virtual != EntityId::none)
    out.slots = classes_.rec(rec.vbase_layout->primary_virtual).dynamic->slots;
  const auto replace_destructor = [&](EntityId destructor, bool pure) {
    bool replaced = false;
    for (auto& slot : out.slots) {
      if (slot.kind == sema::VirtualSlotKind::function) continue;
      slot.function = destructor;
      slot.pure = pure;
      replaced = true;
    }
    return replaced;
  };
  for (const sema::MemberDeclRec& m : rec.members) {
    // Immediate virtuals participate in class semantics but have no ABI entry or key.
    if (!m.is_virtual || m.is_consteval) continue;
    if (m.is_template) return std::nullopt;
    if (m.is_dtor) {
      if (!replace_destructor(m.entity, m.is_pure)) {
        out.slots.push_back({m.entity, sema::VirtualSlotKind::complete_destructor, m.is_pure});
        out.slots.push_back({m.entity, sema::VirtualSlotKind::deleting_destructor, m.is_pure});
      }
    } else if (const auto slot = m.overridden_virtual != EntityId::none ? out.slot_of(m.overridden_virtual) : std::nullopt) {
      out.slots[*slot] = {m.entity, sema::VirtualSlotKind::function, m.is_pure};
    } else if (const auto same = std::ranges::find_if(out.slots, [&](const sema::VirtualSlot& s) {
                 return s.kind == sema::VirtualSlotKind::function && same_virtual_signature(s.function, m.entity);
               });
               rec.vbase_layout && same != out.slots.end()) {
      // It overrides the primary base's function and also a virtual base's (#1780).
      *same = {m.entity, sema::VirtualSlotKind::function, m.is_pure};
    } else {
      // Overriding only a secondary base's function, it has a slot of its own here (§2.5.2).
      out.slots.push_back({m.entity, sema::VirtualSlotKind::function, m.is_pure});
    }
    // The key function: declared in the class, not pure, and not inline there. An implicit
    // specialization has none: its members are defined wherever they are used.
    if (!head.template_depth && out.key_function == EntityId::none && !m.is_pure && !m.is_deleted) {
      const auto decl = member_decl(m.entity);
      const auto sem = decl ? decl_sema(*decl) : std::nullopt;
      if (!sem) return std::nullopt;
      using namespace sema::decl_flag;
      if (!(sem->flags & (definition | inline_ | constexpr_ | consteval_ | deleted))) out.key_function = m.entity;
    }
  }
  // An implicit destructor overrides a virtual base destructor ([class.dtor]); one that overrides
  // only a secondary base's has its entries after the declared functions'.
  if (rec.virtual_destructor && rec.declared_destructor == EntityId::none) {
    if (rec.destructor == EntityId::none) return std::nullopt;
    if (!replace_destructor(rec.destructor, false)) {
      out.slots.push_back({rec.destructor, sema::VirtualSlotKind::complete_destructor, false});
      out.slots.push_back({rec.destructor, sema::VirtualSlotKind::deleting_destructor, false});
    }
  }
  out.vcalls = vcall_entries(rec, out);
  if (rec.vbase_layout) {
    if (!virtual_group(item, cls, rec, &out, diags)) return std::nullopt;
    return out;
  }
  // The final overrider here of a base's slot: this class's destructor, or its member that has the
  // slot function's name and parameter-type-list ([class.virtual]/2).
  const auto own_overrider = [&](const sema::VirtualSlot& slot) -> std::optional<sema::VirtualSlot> {
    if (slot.kind != sema::VirtualSlotKind::function) {
      const auto own = std::ranges::find_if(out.slots, [&](const sema::VirtualSlot& s) { return s.kind == slot.kind; });
      if (own == out.slots.end()) return std::nullopt;
      return *own;
    }
    const auto& function = w_->entities.rec(slot.function);
    const auto& interner = w_->ins.types;
    const auto signature = interner.get<ast::TFunction>(w_->types.canonical(function.type));
    const bool conversion = w_->ins.names.spelling(function.name) == lex::conversion_function_name;
    for (const sema::MemberDeclRec& m : rec.members) {
      if (!m.is_virtual || m.is_dtor || m.is_consteval || m.name != function.name) continue;
      const auto own = interner.get<ast::TFunction>(w_->types.canonical(m.type));
      if (own.params != signature.params || own.variadic != signature.variadic || own.cv != signature.cv ||
          own.ref != signature.ref || (conversion && w_->types.canonical(w_->types.rec(m.type).inner) !=
                                                         w_->types.canonical(w_->types.rec(function.type).inner)))
        continue;
      return sema::VirtualSlot{m.entity, sema::VirtualSlotKind::function, m.is_pure};
    }
    return std::nullopt;
  };
  const auto secondary = [&](std::vector<u32> path, std::span<const sema::VirtualSlot> slots, std::span<const u32> depths) {
    sema::SecondaryTable table{std::move(path), {}, {}};
    for (u32 k = 0; k < slots.size(); ++k) {
      const auto own = own_overrider(slots[k]);
      table.slots.push_back(own ? *own : slots[k]);
      table.depths.push_back(own ? 0 : depths[k] + 1);
    }
    out.secondaries.push_back(std::move(table));
  };
  // Itanium §2.5.2: the secondary tables in inheritance graph preorder, a primary base sharing
  // its derived class's table.
  for (u32 i = 0; i < rec.bases.size(); ++i) {
    const sema::ClassRec* base = classes_.find(rec.bases[i].cls);
    if (!base->dynamic) continue;
    if (!out.primary_base || i != out.primary) {
      const std::vector<u32> zero(base->dynamic->slots.size(), 0);
      secondary({i}, base->dynamic->slots, zero);
    }
    for (const sema::SecondaryTable& inner : base->dynamic->secondaries) {
      // BOOTSTRAP: -Warray-bounds: reserved and appended. At -O3 GCC 16.2 reports libycxx's
      // in-place append after a one-element vector as writing past its allocation (#748).
      // Without the bug: `std::vector<u32> path{i};` and `path.append_range(inner.path);`
      std::vector<u32> path;
      path.reserve(1 + inner.path.size());
      path.push_back(i);
      path.append_range(inner.path);
      secondary(std::move(path), inner.slots, inner.depths);
    }
  }
  return out;
}

// A member's declaration: a class template specialization's own, not its pattern's.
std::optional<ast::DeclSema> Program::member_declaration(EntityId member) {
  const auto decl = member_decl(member);
  if (!decl) return std::nullopt;
  const auto of = member_patterns_.find(std::to_underlying(member));
  if (of == member_patterns_.end()) return decl_sema(*decl);
  for (const ast::DeclSema& d : w_->ins.seqs.elements(class_member_sema(of->second.item, of->second.spec).decls))
    if (d.entity == member) return d;
  return std::nullopt;
}

std::optional<u64> Program::class_size(EntityId cls, bool alignment) {
  const u32 key = std::to_underlying(cls);
  const auto written = class_items_.find(key);
  const auto pattern = class_patterns_.find(key);  // a specialization's
  if (written == class_items_.end() && pattern == class_patterns_.end()) return std::nullopt;
  const u32 item = pattern != class_patterns_.end() ? pattern->second : written->second;
  AtItem q(*this, item, true);
  q.own_class_complete = true;
  if (pattern != class_patterns_.end()) q.at_point = end();  // a specialization is complete where it is instantiated
  ast::Builder b(w_->ins, &arena_);
  std::vector<engine::Diagnostic> diags;
  sema::Sema s(*w_, b, q, diags, id(item), 0);
  return s.layout_of(w_->types.class_type(cls), alignment);
}

std::optional<std::vector<u64>> Program::base_offsets(EntityId cls) {
  auto layout = laid_out(cls);
  if (!layout) return std::nullopt;
  return std::move(layout->base_offsets);
}

std::optional<std::vector<u64>> Program::virtual_base_offsets(EntityId cls) {
  auto layout = laid_out(cls);
  if (!layout) return std::nullopt;
  return std::move(layout->virtual_base_offsets);
}

std::optional<ast::RecordLayout> Program::laid_out(EntityId cls) {
  const u32 key = std::to_underlying(cls);
  const auto written = class_items_.find(key);
  const auto pattern = class_patterns_.find(key);
  if (written == class_items_.end() && pattern == class_patterns_.end()) return std::nullopt;
  const u32 item = pattern != class_patterns_.end() ? pattern->second : written->second;
  AtItem q(*this, item, true);
  q.own_class_complete = true;
  if (pattern != class_patterns_.end()) q.at_point = end();
  ast::Builder b(w_->ins, &arena_);
  std::vector<engine::Diagnostic> diags;
  sema::Sema s(*w_, b, q, diags, id(item), 0);
  return s.class_layout(cls);
}

ast::DeclSema Program::implicit_constructor_declaration(EntityId cls, bool copy, bool nonthrowing, bool const_source) {
  sema::Types& types = w_->types;
  const QualType ct = types.class_type(cls);
  ast::Builder b(w_->ins, &arena_);
  const std::string cname(w_->ins.names.spelling(w_->entities.rec(cls).name));
  std::vector<QualType> ps;
  std::vector<ast::ParamSema> params;
  if (copy) {
    ps.push_back(types.lvalue_ref(const_source ? types.add_cv(ct, sema::Cv::const_) : ct));
    params.push_back({EntityId::none, ps[0], w_->ins.names.intern("other"), NodeId::none, 0});
  }
  const QualType type = types.function(types.builtin(sema::Builtin::void_), ps, false, LangLinkage::cxx, sema::Cv::none,
                                       ast::RefQual::none, nonthrowing);
  ast::DeclSema d{};
  d.kind = ast::DeclKind::function;
  d.type = type;
  d.linkage = ast::Linkage::external;
  d.storage = ast::Storage::none;
  d.access = ast::Access::public_;
  d.flags = sema::decl_flag::member | sema::decl_flag::implicit | sema::decl_flag::definition | sema::decl_flag::inline_ |
            sema::decl_flag::constructor;
  d.attributes = b.seq(std::span<const NodeId>{});
  d.constraint = NodeId::none;
  d.constraints = ast::ConstId::none;
  d.contracts = NodeId::none;
  d.params = b.seq(std::span<const ast::ParamSema>(params));
  d.template_params = b.seq(std::span<const ast::TemplateParamSema>{});
  d.entity = w_->entities.entity({sema::EntityKind::constructor, w_->ins.names.intern(cname), type, LangLinkage::cxx,
                                  ast::Linkage::external, {}, cls});
  return b.commit(d);
}

EntityId Program::synthesize_constructor(u32 item, EntityId cls, bool copy, bool nonthrowing, bool const_source) {
  synth_.push_back({item, implicit_constructor_declaration(cls, copy, nonthrowing, const_source),
                    copy ? SpecialMember::copy_constructor : SpecialMember::default_constructor});
  return synth_.back().decl.entity;
}

EntityId Program::inheriting_constructor(EntityId cls, EntityId origin, std::span<const std::vector<EntityId>> paths,
                                        QualType type) {
  if (const auto found = inheriting_ctors_.find({cls, origin}); found != inheriting_ctors_.end()) return found->second;
  const auto key = std::to_underlying(cls);
  const auto written = class_items_.find(key);
  const auto pattern = class_patterns_.find(key);
  if (written == class_items_.end() && pattern == class_patterns_.end()) return EntityId::none;
  const u32 item = pattern != class_patterns_.end() ? pattern->second : written->second;
  sema::Types& types = w_->types;
  const sema::TypeRec fn = types.rec(type);
  // A C variadic constructor's arguments cannot be forwarded ([class.inhctor.init]/1, #2690).
  const auto* record = classes_.find(cls);
  if (fn.variadic || !record) return EntityId::none;
  std::map<EntityId, std::vector<std::vector<EntityId>>> tails;
  for (const auto& path : paths)
    tails[path.front()].emplace_back(path.begin() + 1, path.end());
  InheritedConstructor target{origin, {}, {}};
  for (const auto& [base, rest] : tails) {
    const auto direct = std::ranges::find(record->bases, base, &sema::BaseRec::cls);
    if (direct == record->bases.end()) return EntityId::none;
    const EntityId callee = rest.front().empty() ? origin : inheriting_constructor(base, origin, rest, type);
    if (callee == EntityId::none) return EntityId::none;
    auto& initializers = direct->virtual_ ? target.virtual_bases : target.direct_bases;
    initializers.emplace(base, callee);
    if (const auto inherited = inherited_ctor_targets_.find(callee); inherited != inherited_ctor_targets_.end())
      target.virtual_bases.insert(inherited->second.virtual_bases.begin(), inherited->second.virtual_bases.end());
  }
  ast::Builder b(w_->ins, &arena_);
  std::vector<ast::ParamSema> params;
  for (std::size_t i = 0; i < fn.params.size(); ++i)
    params.push_back({EntityId::none, fn.params[i], w_->ins.names.intern(std::format("__p{}", i)), NodeId::none, 0});
  ast::DeclSema d{};
  d.kind = ast::DeclKind::function;
  d.type = types.function(types.builtin(sema::Builtin::void_), fn.params, false, LangLinkage::cxx, sema::Cv::none,
                          ast::RefQual::none, fn.fn_noexcept);
  d.linkage = ast::Linkage::external;
  d.storage = ast::Storage::none;
  d.access = ast::Access::public_;
  d.flags = sema::decl_flag::member | sema::decl_flag::implicit | sema::decl_flag::definition | sema::decl_flag::inline_ |
            sema::decl_flag::constructor;
  d.attributes = b.seq(std::span<const NodeId>{});
  d.annotations = b.seq(std::span<const ast::AnnotationSema>{});
  d.constraint = NodeId::none;
  d.constraints = ast::ConstId::none;
  d.contracts = NodeId::none;
  d.params = b.seq(std::span<const ast::ParamSema>(params));
  d.template_params = b.seq(std::span<const ast::TemplateParamSema>{});
  d.entity = w_->entities.entity({sema::EntityKind::constructor, w_->entities.rec(cls).name, d.type, LangLinkage::cxx,
                                  ast::Linkage::external, {}, cls});
  defaulted_constructors_.insert_or_assign(d.entity, DefaultedConstructor{{item, b.commit(d), SpecialMember::inheriting_constructor}});
  inherited_ctor_targets_.emplace(d.entity, std::move(target));
  inheriting_ctors_.emplace(std::pair{cls, origin}, d.entity);
  return d.entity;
}

// [class.default.ctor]/4, [class.base.init]/9: the implicit default constructor runs each default
// member initializer. A member of class type is initialized as the written initializer says
// ([dcl.init.list], [over.match.list]), which the expansion of a default-initialized aggregate does
// not model (`Sema::can_replay_default_members`): the constructor is a function, defined where it
// is used as a defaulted one is ([dcl.fct.def.default]/5). It is constexpr if its definition can
// be constant-evaluated, and potentially throwing if one of its initializers is ([except.spec]/8).
void Program::default_member_constructor(u32 item, EntityId cls, sema::ClassRec& rec) {
  auto& types = w_->types;
  if (rec.union_ || rec.closure || rec.polymorphic || rec.vbase_layout || rec.user_ctors || rec.default_deleted ||
      rec.defaulted_default_ctor != EntityId::none || rec.implicit_default_ctor != EntityId::none ||
      types.is_dependent(types.class_type(cls)))
    return;
  if (std::ranges::none_of(rec.fields, [&](const sema::FieldRec& f) {
        return f.dmi && types.is_class(types.innermost_array_element(f.type));
      }))
    return;
  const ast::DeclSema decl = implicit_constructor_declaration(cls, false, false, true);
  rec.implicit_default_ctor = decl.entity;
  defaulted_constructors_.insert_or_assign(decl.entity, DefaultedConstructor{{item, decl, SpecialMember::default_constructor}});
}

// A dynamic class's implicit constructors install its vptr, so they are functions of their own;
// a class containing one copies it through that class's copy constructor ([class.copy.ctor]).
void Program::dynamic_special_members(u32 item, EntityId cls, sema::ClassRec& rec) {
  auto& types = w_->types;
  const QualType ct = types.class_type(cls);
  if (rec.union_ || rec.closure || types.is_dependent(ct)) return;
  std::vector<QualType> subobjects;
  for (const sema::BaseRec& b : rec.bases) subobjects.push_back(types.class_type(b.cls));
  for (const sema::FieldRec& f : rec.fields) subobjects.push_back(f.type);
  if (!rec.user_ctors && !rec.default_deleted && rec.defaulted_default_ctor == EntityId::none) {
    // [except.spec]: potentially throwing when a subobject's default initialization may be.
    // Default member initializers and user-declared constructors count as potentially throwing
    // (an approximation, #1157).
    const auto nothrow_default = [&](this auto&& self, QualType t) -> bool {
      t = types.innermost_array_element(t);
      if (!types.is_class(t)) return true;
      const auto* r = classes_.find(types.class_of(t));
      if (!r) return false;
      if (r->implicit_default_ctor != EntityId::none)
        return types.rec(w_->entities.rec(r->implicit_default_ctor).type).fn_noexcept;
      return !r->user_ctors && !r->closure && std::ranges::none_of(r->fields, &sema::FieldRec::dmi) &&
             std::ranges::all_of(r->bases, [&](const sema::BaseRec& b) { return self(types.class_type(b.cls)); }) &&
             std::ranges::all_of(r->fields, [&](const sema::FieldRec& f) { return self(f.type); });
    };
    const bool nonthrowing = std::ranges::none_of(rec.fields, &sema::FieldRec::dmi) &&
                             std::ranges::all_of(subobjects, nothrow_default);
    rec.implicit_default_ctor = synthesize_constructor(item, cls, false, nonthrowing, true);
    dynamic_synthesized_.emplace(rec.implicit_default_ctor, synth_.size() - 1);
  }
  // A virtual destructor defaulted on its first declaration is defined there ([dcl.fct.def.default]).
  // One that is not virtual waits in `defaulted_destructors_`, as in any class.
  if (rec.dynamic && rec.virtual_destructor && rec.declared_destructor != EntityId::none && rec.destructor == rec.declared_destructor) {
    const auto declaration = destructor_declarations_.find(rec.declared_destructor);
    auto sem = member_declaration(rec.declared_destructor);
    if (declaration != destructor_declarations_.end() && declaration->second.defaulted && sem) {
      sem->flags |= sema::decl_flag::definition | sema::decl_flag::inline_;
      synth_.push_back({item, *sem, SpecialMember::destructor});
    }
  }
  if (rec.copy_ctor == EntityId::none && !rec.copy_deleted && rec.defaulted_copy != sema::CopyState::unsupported &&
      std::ranges::none_of(rec.members, [&](const sema::MemberDeclRec& m) {
        if (m.is_ctor && copy_move_constructor_parameter(m, ct)) return true;
        // [class.copy.ctor]/6: a user-declared move assignment, not the implicit one.
        const bool implicit = m.copy_assignment != sema::CopyAssignment::none && !m.explicit_defaulted_assignment;
        const auto assignment = implicit ? std::nullopt : assignment_parameter(m, ct);
        return assignment && types.rec(*assignment).rvalue_ref;
      }))
  {
    rec.copy_ctor = synthesize_constructor(item, cls, true, false, rec.defaulted_copy_const);
    dynamic_synthesized_.emplace(rec.copy_ctor, synth_.size() - 1);
  }
}

// Itanium C++ ABI §2.4 for a class with virtual bases; none for a class without, or with a base
// whose layout is not supported.
std::optional<sema::VirtualBaseLayout> Program::virtual_base_layout(const sema::ClassRec& rec) {
  const auto has_vbases = [&](const sema::BaseRec& base) {
    const auto* record = classes_.find(base.cls);
    return base.virtual_ || (record && record->vbase_layout);
  };
  if (rec.union_ || rec.closure || rec.unapplied_layout || std::ranges::none_of(rec.bases, has_vbases)) return std::nullopt;
  sema::VirtualBaseLayout out;
  // Every base needs a supported layout of its own: a dynamic one, or none needed.
  const auto supported = [&](const sema::ClassRec& r) {
    return !r.virtual_layout_unsupported && !r.unapplied_layout &&
           (!r.layout_requires_virtual_support || r.dynamic || r.vbase_layout || r.peer_virtual_layout != sema::PeerVirtualLayout::none);
  };
  const auto dynamic = [](const sema::ClassRec& r) { return r.polymorphic || r.dynamic || r.vbase_layout; };
  std::optional<u32> primary;
  for (u32 i = 0; i < rec.bases.size(); ++i) {
    const auto* record = classes_.find(rec.bases[i].cls);
    if (!record || !record->defined || !supported(*record)) return std::nullopt;
    if (!rec.bases[i].virtual_ && !primary && dynamic(*record)) primary = i;
  }
  // The virtual bases in inheritance graph order: depth first, each visited once.
  const auto walk = [&](this auto&& self, const sema::ClassRec& r) -> bool {
    for (const sema::BaseRec& edge : r.bases) {
      if (edge.virtual_ && std::ranges::contains(out.virtual_bases, edge.cls)) continue;
      const auto* record = classes_.find(edge.cls);
      if (!record) return false;
      if (edge.virtual_) out.virtual_bases.push_back(edge.cls);
      if (!self(*record)) return false;
    }
    return true;
  };
  if (!walk(rec)) return std::nullopt;
  const auto construction = [&](this auto&& self, const sema::ClassRec& r) -> void {
    for (const sema::BaseRec& edge : r.bases) {
      if (edge.virtual_ && std::ranges::contains(out.construction_order, edge.cls)) continue;
      self(*classes_.find(edge.cls));
      if (edge.virtual_) out.construction_order.push_back(edge.cls);
    }
  };
  construction(rec);
  // [Itanium §2.4 II.1]: a nearly empty virtual base supplies the vptr when there is no
  // nonvirtual dynamic base.
  for (EntityId v : out.virtual_bases) {
    const auto* record = classes_.find(v);
    if (!record || !dynamic(*record)) continue;
    if (const auto& nested = record->vbase_layout;
        nested && (record->fields.empty() || nested->primary_virtual != EntityId::none ||
                   !nested->embedded_virtual_bases.empty())) return std::nullopt;
    const auto layout = laid_out(v);
    if (!layout) return std::nullopt;
    if (primary || out.primary_virtual != EntityId::none || !record->polymorphic || !record->fields.empty() ||
        layout->nvsize != w_->target.pointer_size) continue;
    if (std::ranges::any_of(record->unnamed_bit_fields, [](const auto& field) { return field.bit_width || field.wide_bit_width; }))
      continue;
    if (std::ranges::all_of(layout->placed.empties, [](const auto& empty) {
          return empty.base == 0 && empty.max_offset == 0;
        })) {
      // A displaced primary's empty subobjects belong to the shared virtual subobject.
      if (!record->dynamic || !layout->placed.empties.empty()) return std::nullopt;
      out.primary_virtual = v;
    }
  }
  // An indirect primary virtual base occupies its first owner's nonvirtual subobject.
  for (u32 i = 0; i < rec.bases.size(); ++i) {
    const auto& base = rec.bases[i];
    if (base.virtual_) continue;
    const auto& inherited = classes_.rec(base.cls).vbase_layout;
    if (!inherited || (inherited->primary_virtual == EntityId::none && inherited->embedded_virtual_bases.empty()))
      continue;
    const auto offsets = virtual_base_offsets(base.cls);
    if (!offsets) return std::nullopt;
    if (out.embedded_virtual_bases.empty()) out.embedded_virtual_bases.resize(out.virtual_bases.size());
    for (std::size_t j = 0; j < inherited->virtual_bases.size(); ++j) {
      const EntityId v = inherited->virtual_bases[j];
      if (v != inherited->primary_virtual &&
          (inherited->embedded_virtual_bases.empty() || !inherited->embedded_virtual_bases[j])) continue;
      const auto position = std::ranges::find(out.virtual_bases, v);
      if (position == out.virtual_bases.end()) return std::nullopt;
      auto& owner = out.embedded_virtual_bases[std::size_t(position - out.virtual_bases.begin())];
      if (!owner) owner = ast::VirtualBasePlacement{i, (*offsets)[j]};
    }
  }
  out.vptr = !primary && out.primary_virtual == EntityId::none;
  if (primary) out.nonvirtual.push_back(*primary);
  for (u32 i = 0; i < rec.bases.size(); ++i)
    if (!rec.bases[i].virtual_ && i != primary) out.nonvirtual.push_back(i);
  out.primary_vcall_base = out.primary_virtual;
  if (primary)
    if (const auto* record = classes_.find(rec.bases[*primary].cls); record && record->vbase_layout) {
      out.vbase_offsets = record->vbase_layout->vbase_offsets;
      out.primary_vcall_base = record->vbase_layout->primary_vcall_base;
    }
  if (out.primary_vcall_base != EntityId::none)
    out.primary_vcall_count = u32(classes_.rec(out.primary_vcall_base).dynamic->vcalls.size());
  for (EntityId v : out.virtual_bases)
    if (!std::ranges::contains(out.vbase_offsets, v)) out.vbase_offsets.push_back(v);
  return out;
}

void Program::complete_virtual_members(u32 item, EntityId cls, sema::ClassRec& rec, std::span<const ast::MemberRec> members,
                                       bool member_declarations_valid, std::vector<engine::Diagnostic>* diags) {
  // A template's own class is no object's type: nothing lays it out or makes one ([temp.dep.type]).
  if (w_->types.is_dependent(w_->types.class_type(cls))) {
    rec.virtual_layout_unsupported = false;
    return;
  }
  // The layout of its virtual bases first: its table group follows it (#1780).
  rec.vbase_layout = virtual_base_layout(rec);
  if (rec.polymorphic) {
    const bool ordinary = w_->entities.rec(cls).templ == EntityId::none;
    if (ordinary) rec.peer_virtual_layout = peer_virtual_layout(item, cls, rec, members);
    if (ordinary && rec.peer_virtual_layout == sema::PeerVirtualLayout::none)
      rec.peer_automatic_primary_base = peer_automatic_primary_base(item, cls, rec, members);
    if (rec.peer_virtual_layout == sema::PeerVirtualLayout::none && rec.peer_automatic_primary_base == EntityId::none &&
        member_declarations_valid)
      rec.dynamic = dynamic_class(item, cls, rec, members, diags);
    if (member_declarations_valid && !rec.dynamic && !rec.vbase_layout)
      virtual_group(item, cls, rec, nullptr, diags ? diags : &end_diags_);
  }
  // A class with virtual bases is laid out by `vbase_layout`; its virtual calls, constructors
  // and tables are not supported yet (#310), and the back end refuses to emit them.
  const bool vbases = std::ranges::any_of(rec.bases, [&](const sema::BaseRec& base) {
    const auto* record = classes_.find(base.cls);
    return base.virtual_ || (record && record->vbase_layout);
  });
  rec.virtual_layout_unsupported = (rec.polymorphic && !rec.dynamic && !rec.vbase_layout) || (vbases && !rec.vbase_layout) ||
      std::ranges::any_of(rec.bases, [&](const sema::BaseRec& base) {
        return classes_.virtual_layout_unsupported(w_->types.class_type(base.cls));
      }) ||
      std::ranges::any_of(rec.fields, [&](const sema::FieldRec& field) {
        return classes_.virtual_layout_unsupported(field.type);
      });
  if (member_declarations_valid && rec.layout_requires_virtual_support && !rec.virtual_layout_unsupported)
    dynamic_special_members(item, cls, rec);
  else if (member_declarations_valid && !rec.layout_requires_virtual_support)
    default_member_constructor(item, cls, rec);
}

// [class.abstract]: the pure virtual functions that are final overriders, from its base's and its
// own. An immediate one counts as any other.
void Program::pure_final_overriders(sema::ClassRec& rec, EntityId cls) {
  if (!rec.polymorphic || w_->types.is_dependent(w_->types.class_type(cls))) return;
  // A pure function of a virtual base is overridden in every path once one base overrides it,
  // since they share its subobject ([class.virtual]/2, [class.mi]/4).
  const auto reaches = [&](this auto&& self, EntityId from, EntityId to) -> bool {
    const auto* r = classes_.find(from);
    return r && std::ranges::any_of(r->bases, [&](const sema::BaseRec& b) { return b.cls == to || self(b.cls, to); });
  };
  const auto overridden_in_some_base = [&](EntityId pure) {
    const EntityId owner = w_->entities.rec(pure).scope;
    const auto virtual_base = [&](this auto&& self, std::span<const sema::BaseRec> bases) -> bool {
      return std::ranges::any_of(bases, [&](const sema::BaseRec& b) {
        const auto* r = classes_.find(b.cls);
        return (b.virtual_ && b.cls == owner) || (r && self(std::span<const sema::BaseRec>(r->bases)));
      });
    };
    if (!virtual_base(rec.bases)) return false;
    return std::ranges::any_of(rec.bases, [&](const sema::BaseRec& edge) {
      const auto* base = classes_.find(edge.cls);
      return base && edge.cls != owner && reaches(edge.cls, owner) && !std::ranges::contains(base->pure_final_overriders, pure);
    });
  };
  for (const sema::BaseRec& edge : rec.bases)
    if (const auto* base = classes_.find(edge.cls))
      for (EntityId pure : base->pure_final_overriders)
        if (!std::ranges::contains(rec.pure_final_overriders, pure) && !overridden_in_some_base(pure))
          rec.pure_final_overriders.push_back(pure);
  // A member overrides every inherited virtual function with its name and parameter-type-list
  // ([class.virtual]/2), through each base; a destructor, every inherited destructor.
  const auto overridden_by = [&](const sema::MemberDeclRec& member, EntityId inherited) {
    if (member.overridden_virtual == inherited) return true;
    const auto& base = w_->entities.rec(inherited);
    if (member.is_dtor) return base.kind == sema::EntityKind::destructor;
    if (!member.is_virtual || base.name != member.name || base.kind != sema::EntityKind::function) return false;
    const auto& interner = w_->ins.types;
    const auto a = interner.get<ast::TFunction>(w_->types.canonical(base.type));
    const auto b = interner.get<ast::TFunction>(w_->types.canonical(member.type));
    return a.params == b.params && a.variadic == b.variadic && a.cv == b.cv && a.ref == b.ref;
  };
  for (const auto& member : rec.members) {
    if (member.is_virtual)
      std::erase_if(rec.pure_final_overriders, [&](EntityId inherited) { return overridden_by(member, inherited); });
    if (member.is_pure) rec.pure_final_overriders.push_back(member.entity);
  }
}

// [class.default.ctor]/2, [class.copy.ctor]/10: an implicit constructor whose initialization
// cannot be formed is deleted. Its body is analysed once the class is complete.
bool Program::default_initializes(const Synthesized& s, u32 point) {
  ast::Builder b(w_->ins, &arena_);
  std::vector<engine::Diagnostic> diags;
  AtItem q(*this, s.item, true);
  q.own_class_complete = true;
  q.at_point = point;
  sema::Sema sm(*w_, b, q, diags, id(s.item), 0);
  sm.current_class = w_->entities.rec(s.decl.entity).scope;
  sm.current_function = s.decl.entity;
  sm.in_function_body = true;
  sm.this_type = this_type(s.decl);
  sm.push_scope();
  const sema::ClassRec& rec = classes_.rec(sm.current_class);
  bool valid = true;
  for (const sema::BaseRec& base : rec.bases) {
    const QualType type = w_->types.class_type(base.cls);
    const auto* record = classes_.find(base.cls);
    valid &= (record && record->dynamic
                  ? sm.construct(type, {}, 0, 0, sema::Construction::default_init, sema::ConstructorDestination::polymorphic_base)
                  : sm.default_init(type, 0, 0)).ok();
  }
  for (const sema::FieldRec& f : rec.fields)
    if (!f.dmi && f.init == ConstId::none) valid &= !w_->types.is_reference(f.type) && sm.default_init(f.type, 0, 0).ok();
  sm.pop_scope();
  return valid && !sm.has_error_since(0);
}

void Program::validate_dynamic_constructors(sema::ClassRec& rec) {
  const auto valid = [&](EntityId ctor) {
    const auto synthesized = dynamic_synthesized_.find(ctor);
    if (synthesized == dynamic_synthesized_.end()) return true;
    const Synthesized& s = synth_[synthesized->second];
    const auto point = class_points_.find(std::to_underlying(w_->entities.rec(ctor).scope));
    if (point == class_points_.end()) return synthesized_body(synthesized->second).tree != NodeId::none;
    // A specialization's is defined at the end of the unit. Whether it is deleted is asked where
    // the class is instantiated, where its subobjects are complete, and does not depend on its
    // default member initializers ([temp.inst]/3).
    if (s.kind == SpecialMember::copy_constructor) return synthesize_body(s, point->second).tree != NodeId::none;
    return default_initializes(s, point->second);
  };
  if (rec.implicit_default_ctor != EntityId::none && !valid(rec.implicit_default_ctor)) {
    rec.implicit_default_ctor = EntityId::none;
    rec.default_deleted = true;
  }
  if (rec.copy_ctor != EntityId::none && !valid(rec.copy_ctor)) {
    rec.copy_ctor = EntityId::none;
    rec.copy_deleted = true;
  }
}

std::optional<Program::DerivedVirtualDestructor> Program::derived_virtual_destructor_layout(EntityId cls) const {
  using enum lex::Tk;
  const auto& target = w_->target;
  if (!target.supports(ast::NativeOperation::derived_virtual_destructor) || r_->has_clang_attribute_pragma)
    return std::nullopt;
  const auto* derived = classes_.find(cls);
  if (!derived || derived->dynamic || derived->bases.size() != 1 || !derived->fields.empty()) return std::nullopt;
  const auto& edge = derived->bases.front();
  if (edge.access != ast::Access::public_ || edge.dependent_in_pattern) return std::nullopt;
  const auto* base = classes_.find(edge.cls);
  if (!base || !base->bases.empty() || base->fields.size() != 1) return std::nullopt;

  const auto plain_destructor = [&](EntityId owner, const sema::ClassRec& record,
                                    bool primary) -> const items::Item* {
    const auto& entity = w_->entities.rec(owner);
    const auto definition = class_items_.find(std::to_underlying(owner));
    if (!record.defined || record.is_final || record.union_ || record.closure || record.is_abstract() ||
        !record.virtual_destructor || !record.destructor_usable || !record.destructor_noexcept.value_or(false) ||
        record.has_explicit_alignment() || record.unapplied_layout || !record.types.empty() || !record.friends.empty() ||
        entity.linkage != ast::Linkage::external || entity.templ != EntityId::none || !is_namespace(entity.scope) ||
        unnamed(namespace_path(entity.scope)) || w_->ins.names.spelling(entity.name).empty() ||
        definition == class_items_.end() || !peer_root_vtable_visible(owner)) return nullptr;
    const auto& head = items_->items[definition->second];
    const auto key = r_->tokens[head.declaration_begin()].kind;
    if ((key != kw_class && key != kw_struct) || head.template_depth || head.specialization ||
        layout_attribute(*r_, head.brace_end, head.end, LayoutAttributes::any) ||
        std::ranges::count_if(head.members, [&](u32 k) {
          return items_->items[k].kind != ItemKind::access_spec;
        }) != (primary ? 2 : 1)) return nullptr;

    const auto declaration = member_decl(record.destructor);
    const auto member = std::ranges::find(record.members, record.destructor, &sema::MemberDeclRec::entity);
    if (!declaration || member == record.members.end() || !member->is_dtor || !member->is_virtual ||
        member->is_pure || member->is_deleted || member->is_final ||
        record.access_of(member->entity) != ast::Access::public_ || !asm_label(member->entity).empty()) return nullptr;
    const auto& written = items_->items[index(declaration->item)];
    if (written.parent != definition->second || written.kind != ItemKind::declaration) return nullptr;
    auto tokens = std::span(r_->tokens).subspan(written.begin, written.end - written.begin);
    const auto accept = [&](lex::Tk kind) {
      if (tokens.empty() || tokens.front().kind != kind) return false;
      tokens = tokens.subspan(1);
      return true;
    };
    const bool written_virtual = accept(kw_virtual);
    if ((primary && !written_virtual) || !accept(tilde) || tokens.empty() ||
        tokens.front().kind != identifier || r_->name(tokens.front()) != w_->ins.names.spelling(entity.name)) return nullptr;
    tokens = tokens.subspan(1);
    if (!accept(l_paren) || !accept(r_paren)) return nullptr;
    accept(kw_noexcept);
    if (!primary && !tokens.empty() && tokens.front().kind == identifier && r_->name(tokens.front()) == "override")
      tokens = tokens.subspan(1);
    return accept(semi) && tokens.empty() ? &written : nullptr;
  };

  const auto* base_destructor = plain_destructor(edge.cls, *base, true);
  if (!base_destructor || !plain_destructor(cls, *derived, false)) return std::nullopt;
  const auto& field = base->fields.front();
  const auto pointer = w_->types.rec(field.type);
  if (field.dmi || field.bit_width || field.no_unique_address ||
      base->access_of(field.entity) != ast::Access::public_ || pointer.kind != sema::TypeKind::pointer ||
      w_->types.is_function(pointer.inner)) return std::nullopt;
  // A canonical pointer can hide alignment carried through an alias or decltype. The
  // only other member is a directly written, unadorned pointer to a builtin type.
  const auto& members = items_->items[base_destructor->parent].members;
  const auto field_item = std::ranges::find_if(members, [&](u32 k) {
    const auto& source = items_->items[k];
    return &source != base_destructor && source.kind != ItemKind::access_spec;
  });
  if (field_item == members.end()) return std::nullopt;
  const auto& source = items_->items[*field_item];
  const auto tokens = std::span(r_->tokens).subspan(source.begin, source.end - source.begin);
  if (source.kind != ItemKind::declaration || tokens.size() < 4 || tokens.back().kind != semi) return std::nullopt;
  const auto name = tokens[tokens.size() - 2];
  if (name.kind != identifier || r_->name(name) != w_->ins.names.spelling(field.name)) return std::nullopt;
  const auto prefix = tokens.first(tokens.size() - 2);
  const auto star_token = std::ranges::find(prefix, star, &lex::Tok::kind);
  const auto cv = [](lex::Tok token) { return token.kind == kw_const || token.kind == kw_volatile; };
  if (star_token == prefix.begin() || star_token == prefix.end() ||
      !std::all_of(prefix.begin(), star_token, [&](lex::Tok token) { return cv(token) || Parser::simple_type_keyword(token.kind); }) ||
      !std::all_of(std::next(star_token), prefix.end(), cv)) return std::nullopt;

  // A dynamic root gets the vptr before its field. The derived record reuses that base at zero.
  const std::array fields{ast::scalar_placed(target.pointer_size, target.pointer_align)};
  const auto base_layout = ast::record_layout({}, fields, false, base->pod, std::to_underlying(edge.cls), &target);
  const std::array bases{base_layout.placed};
  const auto layout = ast::record_layout(bases, {}, false, derived->pod, std::to_underlying(cls));
  if (base_layout.size != 16 || base_layout.align != 8 || layout.size != 16 || layout.align != 8 ||
      layout.base_offsets.front() != 0) return std::nullopt;
  return DerivedVirtualDestructor{edge.cls, derived->destructor, base->destructor, layout.size};
}

std::optional<Program::DerivedVirtualDestructor> Program::derived_virtual_destructor_ownership(EntityId cls) const {
  auto layout = derived_virtual_destructor_layout(cls);
  if (!layout) return std::nullopt;
  const auto derived = decls_.find(std::to_underlying(layout->destructor));
  const auto base = decls_.find(std::to_underlying(layout->base_destructor));
  const auto definition = definitions_.find(std::to_underlying(layout->destructor));
  if (base == decls_.end() || base->second.size() != 1 || definitions_.contains(std::to_underlying(layout->base_destructor)) ||
      derived == decls_.end()) return std::nullopt;
  if (definition == definitions_.end()) {
    if (derived->second.size() != 1) return std::nullopt;
  } else {
    if (derived->second.size() != 2 || !in_global_scope(definition->second)) return std::nullopt;
    layout->owns_derived_key = true;
  }
  return layout;
}

bool Program::peer_root_destructor_observer(EntityId function, EntityId cls) const {
  using enum lex::Tk;
  const auto& observer = w_->entities.rec(function);
  const auto& root = w_->entities.rec(cls);
  if (observer.kind != sema::EntityKind::function || observer.templ != EntityId::none ||
      observer.lang != LangLinkage::cxx || observer.linkage != ast::Linkage::external ||
      observer.scope != root.scope || !asm_label(function).empty() || has_unapplied_declaration_attributes(function))
    return false;
  const auto& types = w_->types;
  const auto signature = types.rec(observer.type);
  if (!signature.fn_noexcept || signature.variadic || !types.is_void(signature.inner) ||
      signature.params.size() != 1 || !types.is_pointer(signature.params.front())) return false;
  const auto pointee = types.pointee(signature.params.front());
  if (!types.is_class(pointee) || types.class_of(pointee) != cls || sema::Types::cv(pointee) != sema::Cv::none)
    return false;

  // The complete unit may add an ABI-affecting redeclaration after the destructor. These
  // bare declarations name the root directly and carry no attributes or language linkage.
  const auto declarations = decls_.find(std::to_underlying(function));
  if (declarations == decls_.end()) return false;
  const auto scope = namespace_path(observer.scope);
  return std::ranges::all_of(declarations->second, [&](const auto& entry) {
    const auto& [item, decl] = entry;
    const auto& source = items_->items[item];
    if (source.kind != ItemKind::declaration || source.template_depth || source.specialization ||
        source.names.size() != 1 || ns_of(item) != scope ||
        in_attributed_namespace(item) || decl.hidden_visibility) return false;
    for (u32 parent = source.parent; parent != items::none; parent = items_->items[parent].parent)
      if (items_->items[parent].kind != ItemKind::namespace_def) return false;
    const u32 begin = source.declaration_begin();
    const auto tokens = std::span(r_->tokens).subspan(begin, source.end - begin);
    std::size_t at = 0;
    const auto accept = [&](lex::Tk kind) {
      if (at == tokens.size() || tokens[at].kind != kind) return false;
      ++at;
      return true;
    };
    const auto named = [&](NameId name) {
      return accept(identifier) && r_->name(tokens[at - 1]) == w_->ins.names.spelling(name);
    };
    if (!accept(kw_void) || !named(observer.name) || !accept(l_paren) || !named(root.name) || !accept(star)) return false;
    accept(identifier);  // optional parameter name
    return accept(r_paren) && accept(kw_noexcept) && accept(semi) && at == tokens.size();
  });
}

bool Program::supports_base_object_variant(EntityId function, const std::set<EntityId>& uncertain_layouts,
                                            std::vector<EntityId>* layout_inputs) const {
  using sema::EntityKind;
  const auto layout_known = [&](EntityId e) {
    if (uncertain_layouts.contains(e)) return false;
    if (layout_inputs) layout_inputs->push_back(e);
    return true;
  };
  const auto& fn = w_->entities.rec(function);
  if ((fn.kind != EntityKind::constructor && fn.kind != EntityKind::destructor) ||
      fn.linkage != ast::Linkage::external || fn.lang != ast::LangLinkage::cxx || fn.templ != EntityId::none ||
      r_->first_visibility_pragma || !layout_known(function) || !asm_label(function).empty()) return false;
  const auto* record = classes_.find(fn.scope);
  if (!record || !record->defined || record->union_ || !record->bases.empty() || record->polymorphic ||
      record->layout_requires_virtual_support || record->unapplied_layout ||
      !std::ranges::all_of(record->fields, [&](const sema::FieldRec& field) {
        const auto type = w_->types.rec(field.type);
        return field.bit_width == 0 && !field.no_unique_address && w_->types.is_scalar(field.type) &&
               (type.kind != sema::TypeKind::enum_ || layout_known(type.entity));
      })) return false;

  // Check every declaration, including class introductions and unannotated definitions reached
  // through a differently annotated namespace reopening.
  const auto plain_declarations = [&](EntityId entity, u16 excluded_flags) {
    if (has_unapplied_declaration_attributes(entity)) return false;
    const auto found = decls_.find(std::to_underlying(entity));
    return found != decls_.end() && std::ranges::all_of(found->second, [&](const auto& declared) {
      const auto& [item, decl] = declared;
      const auto& source = items_->items[item];
      const bool type_definition = source.kind == ItemKind::class_def || source.kind == ItemKind::enum_def;
      const u32 head_end = type_definition ? source.brace_begin : source.has_body() ? source.body_begin : source.end;
      return !(decl.flags & excluded_flags) && !decl.hidden_visibility && !source.specialization &&
             source.template_depth == 0 && !in_attributed_namespace(item) &&
             !layout_attribute(*r_, source.begin, head_end, LayoutAttributes::any) &&
             !(type_definition && layout_attribute(*r_, source.brace_end, source.end, LayoutAttributes::any));
    });
  };
  constexpr u16 excluded = sema::decl_flag::inline_ | sema::decl_flag::deleted | sema::decl_flag::template_;
  if (!plain_declarations(function, excluded)) return false;
  const auto plain_named_type = [&](EntityId scope) {
    while (!is_namespace(scope)) {
      const auto& owner = w_->entities.rec(scope);
      if ((owner.kind != EntityKind::class_ && owner.kind != EntityKind::enum_) ||
          owner.linkage != ast::Linkage::external || owner.templ != EntityId::none ||
          !layout_known(scope) ||
          w_->ins.names.spelling(owner.name).empty() || !plain_declarations(scope, sema::decl_flag::template_)) return false;
      scope = owner.scope;
    }
    return !unnamed(namespace_path(scope));
  };
  if (!plain_named_type(fn.scope)) return false;

  // Types named by the encoding can restrict linkage or visibility, or change the call ABI.
  // Classes passed by value and callback signatures require a broader call ABI check.
  const auto plain_type = [&](this auto&& check, QualType type) -> bool {
    const auto rec = w_->types.rec(type);
    switch (rec.kind) {
      using enum sema::TypeKind;
      case builtin: return true;
      case class_:
      case enum_: return plain_named_type(rec.entity);
      case pointer:
      case reference:
      case array: return check(rec.inner);
      case member_pointer: return check(rec.member_owner) && check(rec.inner);
      default: return false;
    }
  };
  const auto signature = w_->types.rec(fn.type);
  return signature.kind == sema::TypeKind::function && std::ranges::all_of(signature.params, [&](QualType param) {
    return !w_->types.is_class(param) && plain_type(param);
  });
}

bool Program::class_layout_uncertain(EntityId cls, const sema::ClassRec& record, u32 point) const {
  std::set<EntityId> visited;
  const auto annotated_declaration = [&](EntityId tag) {
    const auto found = decls_.find(std::to_underlying(tag));
    return found != decls_.end() && std::ranges::any_of(found->second, [&](const auto& declared) {
      const u32 item = declared.first;
      return item < point && !(declared.second.flags & sema::decl_flag::definition) &&
             record_layout_attribute(*r_, items_->items[item], applied_alignment_specifiers(item));
    });
  };
  auto uncertain = [&](this auto&& visit, EntityId c, const sema::ClassRec& rec) -> bool {
    if (!visited.insert(c).second) return false;
    const EntityId pattern = w_->entities.rec(c).templ;
    if (rec.unapplied_layout || annotated_declaration(c) ||
        (pattern != EntityId::none && annotated_declaration(pattern))) return true;
    const auto subobject = [&](EntityId sub) {
      const auto* layout = classes_.find(sub);
      return layout && visit(sub, *layout);
    };
    // A pointer or reference field uses the target's pointer layout. Only stored objects
    // contribute their own class layout, including the elements of member arrays.
    return std::ranges::any_of(rec.bases, [&](const sema::BaseRec& base) { return subobject(base.cls); }) ||
           std::ranges::any_of(rec.fields, [&](const sema::FieldRec& field) {
             const QualType type = w_->types.innermost_array_element(field.type);
             return w_->types.is_class(type) && subobject(w_->types.class_of(type));
           });
  };
  return uncertain(cls, record);
}

void Program::validate_class_alignment(u32 item, EntityId cls, sema::ClassRec& record,
                                      std::vector<engine::Diagnostic>& diags) {
  auto written = class_alignments_.find(item);
  const bool gcc = compatibility() == ast::Compatibility::gcc;
  const bool clang = compatibility() == ast::Compatibility::clang;
  const auto declared = decls_.find(std::to_underlying(cls));
  if (declared == decls_.end()) return;
  const auto& declarations = declared->second;
  auto prior_alignment = [&](const auto& declaration) {
    return declaration.first < item && class_alignments_.contains(declaration.first);
  };
  const auto& source = items_->items[item];
  if (gcc && (written == class_alignments_.end() || !written->second.value)) {
    // GCC retains the most recent nonzero forward alignment when the definition supplies none.
    for (const auto& declaration : declarations | std::views::filter(prior_alignment)) {
      const auto earlier = class_alignments_.find(declaration.first);
      if (earlier->second.value && (written == class_alignments_.end() || !written->second.value ||
                                   earlier->first > written->first))
        written = earlier;
    }
  }
  if (written == class_alignments_.end()) {
    if (!gcc && std::ranges::any_of(declarations, prior_alignment)) {
      const u32 at = source.names.empty() ? 0 : source.names.front().offset;
      diags.push_back({{std::to_underlying(id(item)), at}, sema::diag_id(Diag::class_alignment_missing), {}});
    }
    return;
  }

  auto& alignment = written->second;
  const bool needs_proven_layout = alignment.value || std::ranges::any_of(declarations, [&](const auto& declaration) {
    return prior_alignment(declaration) && class_alignments_.at(declaration.first).value != 0;
  });
  AtItem q(*this, item, false);
  ast::Builder b(w_->ins, &arena_);
  sema::Sema s(*w_, b, q, diags, id(item), 0);
  bool overflow = false;
  auto layout = s.record_layout(record, cls, &overflow);
  if (!layout && overflow && clang) layout = s.record_layout(record, cls, nullptr, /*ignore_size_limit=*/true);
  if (!layout) {
    if (!overflow && needs_proven_layout) s.diag(alignment.at, Diag::not_supported, Tk::kw_alignas);
    return;
  }
  if (class_layout_uncertain(cls, record, item)) {
    if (needs_proven_layout) s.diag(alignment.at, Diag::class_alignment_uncertain_layout);
    return;
  }
  alignment.natural = layout->align;
  if (gcc || alignment.gnu) {
    if (alignment.value > alignment.natural) record.explicit_alignment = alignment.value;
    return;
  }
  const bool prior_zero = clang && std::ranges::any_of(declarations, [&](const auto& declaration) {
    return prior_alignment(declaration) && !class_alignments_.at(declaration.first).value;
  });
  if (!prior_zero && alignment.value && alignment.value < alignment.natural) {
    s.diag(alignment.at, Diag::class_alignment_weak);
    return;
  }

  // [dcl.align]: absent on a non-defining declaration is fine. A written zero takes the
  // completed class's natural alignment, and still requires a written specifier on the definition.
  for (const auto& declaration : declarations | std::views::filter(prior_alignment)) {
    const u32 previous = declaration.first;
    const auto& prior = class_alignments_.at(previous);
    if (clang) {
      if (prior.value && prior.value != alignment.effective(1)) {
        s.diag(alignment.at, Diag::class_alignment_mismatch);
        return;
      }
      continue;
    }
    if (prior.value && prior.value < alignment.natural) {
      s.diag_at({std::to_underlying(id(previous)), prior.at}, Diag::class_alignment_weak);
      return;
    }
    if (prior.effective(alignment.natural) != alignment.effective(alignment.natural)) {
      s.diag(alignment.at, Diag::class_alignment_mismatch);
      return;
    }
  }
  if (alignment.value > alignment.natural) record.explicit_alignment = alignment.value;
  else if (prior_zero && alignment.value && alignment.value < alignment.natural)
    record.clang_weak_alignment = alignment.value;
}

void Program::diagnose_abstract_static_self_members(const sema::ClassRec& rec, EntityId cls,
                                                    std::vector<engine::Diagnostic>& diags) {
  if (compatibility() != ast::Compatibility::clang) return;
  auto& types = w_->types;
  const bool pattern = types.is_dependent(types.class_type(cls));
  // A directly declared pure member is enough evidence for this check in a template pattern.
  // Inherited abstractness is decided only after replay completes the specialization.
  if (!rec.is_abstract() && !(pattern && std::ranges::any_of(rec.members, &sema::MemberDeclRec::is_pure))) return;

  // A nondefining static declaration can name its own class while the class is incomplete.
  for (const sema::MemberDeclRec& member : rec.members) {
    if (!member.is_static || member.is_function) continue;
    const QualType element = types.innermost_array_element(member.type);
    if (!types.is_class(element) || types.class_of(element) != cls) continue;
    const auto declaration = member_decl(member.entity);
    if (!declaration) continue;
    const u32 item = index(declaration->item);
    // Clang accepts a template-id written directly in the static declaration, even for its own type.
    if (static_template_id_items_.contains(item)) continue;
    if (pattern) {
      // The pattern check applies to declarations. An inline static definition of a dependent
      // type is checked on instantiation ([class.static.data], [temp.inst]).
      const auto written = decl_sema(*declaration);
      if (!written || (written->flags & sema::decl_flag::definition)) continue;
    }
    const auto& source = items_->items[item];
    const auto name = std::ranges::find(source.names, w_->ins.names.spelling(member.name), &items::DeclName::name);
    const u32 at = name == source.names.end() ? 0 : name->offset;
    diags.push_back({{std::to_underlying(declaration->item), at}, sema::diag_id(Diag::abstract_object),
                     {{std::to_underlying(element), types.fp(element)}}});
  }
}

const Result<ast::ClassDef>& Program::class_def(u32 item) {
  if (class_cells_[item]) return *class_cells_[item];
  // A nested class's complete-class contexts see its enclosing classes complete ([class.mem.general]/8).
  // If demanded directly before an enclosing class starts, complete enclosing classes first.
  if (nested_class_def(item)) {
    for (;;) {
      u32 enclosing = items::none;
      for (u32 p = items_->items[item].parent;
           p != items::none && items_->items[p].kind == ItemKind::class_def;
           p = items_->items[p].parent) {
        if (!class_cells_[p] && !enclosing_class_in_progress(p)) enclosing = p;
      }
      if (enclosing == items::none) break;
      (void)class_def(enclosing);
      if (class_cells_[item]) return *class_cells_[item];
    }
  }
  u32 key = class_def_key(item);  // apart from item_sema(item), which may be running and ask for it
  contract_assert(std::ranges::find(running_, key) == running_.end());
  running_.push_back(key);
  Result<ast::ClassDef> out;
  ast::ClassDef def{};
  def.injected_class_name = EntityId::none;
  std::optional<EntityId> cls = class_entity(item);
  // Its head first: the base-clause (`set_bases`).
  if (std::ranges::find(running_, item) == running_.end()) item_sema(item);
  bool member_declarations_valid = true;
  bool can_complete = true;
  const bool restrict_members = typedef_linkage_class(item);
  bool disallowed_member = false;
  ClassContent c = class_content(item, [&](u32 m) -> const ast::ItemSema& {
    const auto& member = item_sema(m);
    member_declarations_valid &= sema::no_errors(member.diags);
    can_complete &= !items_with_failed_assertion_dependencies_.contains(m);
    if (class_assertion(m)) can_complete &= valid_class_assertion(member);
    if (restrict_members)
      for (const auto& declaration : w_->ins.seqs.elements(member.value.decls)) {
        if (declaration.entity == EntityId::none || (declaration.flags & sema::decl_flag::friend_)) continue;
        const auto kind = declaration.kind;
        disallowed_member |= (declaration.flags & sema::decl_flag::template_) ||
                             (kind != ast::DeclKind::data_member && kind != ast::DeclKind::class_ &&
                              kind != ast::DeclKind::enum_ && kind != ast::DeclKind::enumerator);
      }
    return member.value;
  });
  std::vector<ast::MemberRec>& members = c.members;
  std::vector<sema::FieldRec>& fields = c.fields;
  std::vector<sema::MemberDeclRec>& statics = c.statics;
  std::vector<sema::NestedType>& nested = c.nested;
  if (cls && *cls != EntityId::none) {
    // Every unit that defines the class builds its own record (#115), and synthesizes the special
    // members its own object needs.
    sema::ClassRec rec;
    rec.member_declarations_valid = member_declarations_valid;
    if (const auto head = class_heads_.find(item); head != class_heads_.end()) rec.is_final = head->second.is_final;
    rec.union_ = class_rec_is_union(item);
    rec.unapplied_layout = has_unapplied_class_layout(item, c);
    rec.fields = std::move(fields);
    rec.unnamed_bit_fields = std::move(c.unnamed_bit_fields);
    rec.members = std::move(statics);
    rec.types = std::move(nested);
    rec.alias_templates = std::move(c.alias_templates);
    if (auto b = class_bases_.find(std::to_underlying(*cls)); b != class_bases_.end()) rec.bases = b->second;
    if (restrict_members) {
      const auto& source = items_->items[item];
      const u32 offset = source.brace_end - source.begin - 1;
      const auto report = [&](Diag diagnostic) {
        out.diags.push_back({{std::to_underlying(id(item)), offset}, sema::diag_id(diagnostic), {}});
      };
      if (disallowed_member || !c.usings.empty()) report(Diag::typedef_linkage_class_member);
      if (!rec.bases.empty() || class_base_patterns_.contains(item)) report(Diag::typedef_linkage_class_base);
      if (std::ranges::any_of(rec.fields, &sema::FieldRec::dmi)) report(Diag::typedef_linkage_class_initializer);
    }
    for (const ast::MemberRec& m : members) rec.access.push_back({m.entity, m.access});
    introduce_members(*cls, rec, c.usings);
    rec.friends = std::move(c.friends);
    rec.adl_friends = c.adl_friends;
    if (!can_complete) failed_class_assertions_.insert(*cls);
    // Classify the written declarations before special_members appends implicit assignments.
    if (can_complete && member_declarations_valid) record_trivial_copyability(item, *cls, rec, std::nullopt);
    const bool implicit_move = can_complete && special_members(item, *cls, rec, &out.diags);
    pure_final_overriders(rec, *cls);
    if (can_complete) diagnose_abstract_static_self_members(rec, *cls, out.diags);
    if (can_complete) {
      complete_virtual_members(item, *cls, rec, members, member_declarations_valid, &out.diags);
      validate_class_alignment(item, *cls, rec, out.diags);
      if (member_declarations_valid && !rec.unapplied_layout && compatibility() != ast::Compatibility::clang) {
        ast::Builder dummy(w_->ins);
        std::vector<engine::Diagnostic> layout_diags;
        AtItem q(*this, item, true);
        sema::Sema layout_sema(*w_, dummy, q, layout_diags, id(item), 0);
        bool overflow = false;
        (void)layout_sema.record_layout(rec, *cls, &overflow);
        if (overflow) {
          const auto& source = items_->items[item];
          const u32 at = source.names.empty() ? 0 : source.names.front().offset;
          out.diags.push_back({engine::Loc{std::to_underlying(id(item)), at}, sema::diag_id(sema::Diag::record_too_large), {}});
        }
      }
    }
    // Keep the written declarations for error recovery in member bodies. An assertion
    // failure still prevents completion and cannot supply layout or class properties.
    rec.defined = can_complete;
    const EntityId defer_to = nested_class_def(item) ? enclosing_unpublished_class(item) : EntityId::none;
    // A nested class's default member initializer folded with its member saw only the enclosing
    // class's earlier members ([class.mem.general]/8): each use replays it instead.
    if (nested_class_def(item))
      for (sema::FieldRec& field : rec.fields)
        if (field.dmi) field.init = ConstId::none;
    if (defer_to != EntityId::none) {
      // An enclosing class is still being declared; publish this nested class's layout and
      // declarations now, and defer its complete-class checks until the enclosing class publishes.
      classes_.publish(*cls, std::move(rec), [&](sema::ClassRec& fresh) {
        // Its defaulted comparisons need only its own members: the enclosing class's member
        // declarations may compare its objects ([class.compare.default]).
        complete_defaulted_comparisons(*cls, fresh);
      });
      if (can_complete)
        deferred_nested_classes_[defer_to].push_back({item, *cls, member_declarations_valid, implicit_move});
    } else {
      std::vector<DeferredNestedClass> deferred;
      if (auto node = deferred_nested_classes_.extract(*cls); !node.empty()) deferred = std::move(node.mapped());
      // Complete-class checks see the full member set before any function bodies are read.
      classes_.publish(*cls, std::move(rec), [&](sema::ClassRec& fresh) {
        // First: default arguments and member initializers may compare objects of the class.
        complete_defaulted_comparisons(*cls, fresh);
        // Each default is bound on first need, so one that uses another sees it bound, and one
        // that uses itself or a later one is diagnosed (`resolve_member_default`).
        bind_destructor_and_defaults(*cls, fresh, out, deferred);
        for (const auto& nested_cls : deferred) {
          auto* nested_rec = classes_.find_mut(nested_cls.cls);
          if (!nested_rec) continue;
          check_member_exception_patterns(nested_cls.cls, *nested_rec, out);
          if (nested_cls.member_declarations_valid && nested_cls.implicit_move)
            prepare_move_constructor(nested_cls.item, nested_cls.cls, *nested_rec);
          if (nested_cls.member_declarations_valid) check_default_member_initializers(*nested_rec, out);
          validate_dynamic_constructors(*nested_rec);
        }
        check_member_exception_patterns(*cls, fresh, out);
        if (member_declarations_valid && implicit_move) prepare_move_constructor(item, *cls, fresh);
        if (member_declarations_valid) check_default_member_initializers(fresh, out);
        validate_dynamic_constructors(fresh);
      });
    }
  }
  ast::Builder b(w_->ins, &arena_);
  std::vector<ast::BaseSpec> bases;
  if (auto p = class_base_patterns_.find(item); p != class_base_patterns_.end()) {
    for (const ClassBasePattern& pattern : p->second) bases.push_back(pattern.base);
  } else if (cls && *cls != EntityId::none) {
    if (auto i = class_bases_.find(std::to_underlying(*cls)); i != class_bases_.end())
      for (const sema::BaseRec& base : i->second) bases.push_back({w_->types.class_type(base.cls), base.access, base.virtual_, 0});
  }
  def.bases = b.seq(std::span<const ast::BaseSpec>(bases));
  def.members = b.seq(std::span<const ast::MemberRec>(members));
  def.friends = b.seq(std::span<const ast::MemberRec>(c.adl_friends));
  def.synthesized = b.seq(std::span<const ast::DeclSema>{});
  def.nested = b.seq(std::span<const EntityId>{});
  out.value = b.commit(def);
  running_.pop_back();
  class_cells_.at(item) = std::move(out);
  return *class_cells_[item];
}

Program::ClassCompletion* Program::class_completion(EntityId cls) const {
  for (auto* completion = class_completion_; completion; completion = completion->outer)
    if (completion->cls == cls || completion->targets.contains(cls)) return completion;
  return nullptr;
}

void Program::bind_destructor_and_defaults(EntityId cls, sema::ClassRec& rec, Result<ast::ClassDef>& out,
                                           std::span<const DeferredNestedClass> deferred) {
  ClassCompletion completion{cls, rec, out, class_completion_};
  for (const auto& nested_cls : deferred) {
    auto* nested_rec = classes_.find_mut(nested_cls.cls);
    if (nested_rec) completion.targets.emplace(nested_cls.cls, ClassCompletionTarget{nested_cls.cls, nested_rec, &out});
  }
  completion.targets.emplace(cls, ClassCompletionTarget{cls, &rec, &out});
  struct RestoreCompletion {
    ClassCompletion*& current;
    ClassCompletion* outer;
    ~RestoreCompletion() { current = outer; }
  } restore{class_completion_, std::exchange(class_completion_, &completion)};

  // Preserve the presence of each written default during overload resolution. A selected call
  // replays an omitted argument using its declaration's scope. Keep the handles until both the
  // defaults and the destructor specification are bound, so a cached default still obeys scope.
  const ast::ExprInfo info{w_->types.builtin(sema::Builtin::dependent), ast::ValueCategory::prvalue,
                           sema::expr_flag::dependent};
  const NodeId expression = w_->ins.intern(ast::Dependent{info, {}}, 0);
  const auto calls = w_->ins.intern_seq(std::span<const u32>{});
  auto register_defaults = [&](EntityId target_cls, sema::ClassRec& target_rec) {
    for (auto& member : target_rec.members) {
      auto written = member_default_tokens_.find(member.entity);
      if (written == member_default_tokens_.end()) continue;
      const auto decl = member_decls_.at(std::to_underlying(member.entity));
      const u32 item_begin = items_->items[index(decl.item)].begin;
      member.defaults.resize(written->second.size(), NodeId::none);
      for (std::size_t i = 0; i < written->second.size(); ++i) {
        if (!written->second[i]) continue;
        const auto [begin, end] = *written->second[i];
        member.defaults[i] = w_->ins.intern(ast::DefaultArg{info, {expression, 0}, decl.item,
                                                           begin - item_begin, end - item_begin, calls}, 0);
        completion.defaults.emplace(std::pair{member.entity, begin},
                                    PendingMemberDefault{target_cls, &member.defaults[i], i, {begin, end}});
      }
    }
  };
  for (const auto& nested_cls : deferred)
    if (auto* t = completion.target(nested_cls.cls)) register_defaults(t->cls, *t->record);
  register_defaults(cls, rec);

  auto finish_target = [&](ClassCompletionTarget& target) {
    bind_member_defaults(target.cls, *target.record, *target.out, &completion);
    resolve_destructor_exception(completion, target.cls, nullptr, 0);
    for (const auto& member : target.record->members)
      if (member.is_ctor || member.is_function)
        bind_special_member_exception(target.cls, *target.record, *target.out, member.entity);
  };
  for (const auto& nested_cls : deferred)
    if (auto* t = completion.target(nested_cls.cls)) finish_target(*t);
  finish_target(*completion.target(cls));
  // Classes completed while this completion deferred a subobject's specification.
  for (const EntityId pending : std::vector<EntityId>(pending_implicit_destructors_.begin(), pending_implicit_destructors_.end()))
    recompute_implicit_destructor(pending, &completion, nullptr, 0);
  // With no completion still deferred, what remains unknown stays so.
  if (completion.outer == nullptr && deferred_nested_classes_.empty()) pending_implicit_destructors_.clear();
  for (const auto& [checked, wait] :
       std::vector<std::pair<EntityId, PendingVirtualCheck>>(pending_virtual_destructor_checks_.begin(),
                                                             pending_virtual_destructor_checks_.end())) {
    const auto* checked_rec = classes_.find(checked);
    if (!checked_rec) continue;
    if (check_virtual_destructor(wait.item, checked, *checked_rec, wait.deferred_exception, out.diags,
                                 completion.outer != nullptr || !deferred_nested_classes_.empty()))
      pending_virtual_destructor_checks_.erase(checked);
  }
  for (auto& [key, pending] : completion.defaults) *pending.slot = pending.result;
}

std::optional<bool> Program::resolve_destructor_exception(ClassCompletion& completion, EntityId cls,
                                                          sema::Sema* caller, u32 at) {
  auto* target = completion.target(cls);
  if (!target) return std::nullopt;
  if (target->destructor == ReplayState::active) {
    if (caller) caller->diag(at, Diag::recursive_noexcept);
    target->destructor = ReplayState::finished;
    return std::nullopt;
  }
  if (target->destructor == ReplayState::pending) {
    target->destructor = ReplayState::active;
    if (target->record->declared_destructor != EntityId::none &&
        special_member_exception_tokens_.contains(target->record->declared_destructor)) {
      bind_special_member_exception(target->cls, *target->record, *target->out, target->record->declared_destructor);
    } else if (!target->record->destructor_noexcept) {
      // An implicit or non-annotated destructor whose subobject's specification was deferred to
      // this completion: resolve the subobjects and recompute.
      const auto decl = target->record->declared_destructor == EntityId::none
                            ? destructor_declarations_.end()
                            : destructor_declarations_.find(target->record->declared_destructor);
      if (decl == destructor_declarations_.end() || !decl->second.nonthrowing) {
        pending_implicit_destructors_.erase(cls);
        if (const auto value = subobject_destructor_noexcept(*target->record, &completion, caller, at))
          set_implicit_destructor_noexcept(*target->record, *value);
      }
    }
    target->destructor = ReplayState::finished;
  }
  return target->record->destructor_noexcept;
}

// [except.spec]: the implicit destructor's specification from its subobjects' destructors.
std::optional<bool> Program::subobject_destructor_noexcept(const sema::ClassRec& rec, ClassCompletion* completion,
                                                           sema::Sema* caller, u32 at) {
  std::optional<bool> result = true;
  auto check_subobject = [&](QualType t) {
    const QualType elem = w_->types.innermost_array_element(t);
    if (!w_->types.is_class(elem)) return;
    const EntityId sub = w_->types.class_of(elem);
    std::optional<bool> sub_noexcept;
    if (completion && completion->target(sub)) sub_noexcept = resolve_destructor_exception(*completion, sub, caller, at);
    else if (pending_implicit_destructors_.contains(sub)) sub_noexcept = recompute_implicit_destructor(sub, completion, caller, at);
    else if (const auto* r = classes_.find(sub)) sub_noexcept = r->destructor_noexcept;
    if (sub_noexcept == false) result = false;
    else if (!sub_noexcept && result != false) result.reset();
  };
  for (const auto& base : rec.bases) check_subobject(w_->types.class_type(base.cls));
  for (const auto& field : rec.fields) check_subobject(field.type);
  return result;
}

std::optional<bool> Program::recompute_implicit_destructor(EntityId cls, ClassCompletion* completion,
                                                           sema::Sema* caller, u32 at) {
  auto* rec = classes_.find_mut(cls);
  if (!rec) return std::nullopt;
  if (!pending_implicit_destructors_.erase(cls)) return rec->destructor_noexcept;
  if (const auto value = subobject_destructor_noexcept(*rec, completion, caller, at)) {
    set_implicit_destructor_noexcept(*rec, *value);
    return value;
  }
  pending_implicit_destructors_.insert(cls);  // a still-open enclosing class defers a subobject's
  return std::nullopt;
}

void Program::set_implicit_destructor_noexcept(sema::ClassRec& rec, bool nonthrowing) {
  rec.destructor_noexcept = nonthrowing;
  if (rec.declared_destructor == EntityId::none) return;
  const auto decl = destructor_declarations_.find(rec.declared_destructor);
  if (decl == destructor_declarations_.end()) return;
  decl->second.implicit_nonthrowing = nonthrowing;
  if (nonthrowing) return;
  // A destructor defaulted without a written specification takes the implicit one's.
  if (auto d = member_declaration(rec.declared_destructor); d && !d->has_written_noexcept) {
    const auto f = w_->types.rec(d->type);
    d->type = w_->types.function(f.inner, f.params, f.variadic, f.linkage, f.fn_cv, f.fn_ref, false);
    special_member_exception_types_[rec.declared_destructor] = d->type;
    if (auto dd = defaulted_destructors_.find(rec.declared_destructor); dd != defaulted_destructors_.end())
      dd->second.decl.type = d->type;
  }
}

bool Program::destructor_noexcept_deferred(EntityId cls, const sema::ClassRec& rec) const {
  return !rec.destructor_noexcept &&
         (pending_implicit_destructors_.contains(cls) ||
          (rec.declared_destructor != EntityId::none && special_member_exception_tokens_.contains(rec.declared_destructor)));
}

// Checked against each base with a virtual destructor ([class.virtual], [except.spec]/8).
bool Program::check_virtual_destructor(u32 item, EntityId cls, const sema::ClassRec& rec, bool deferred_exception,
                                       std::vector<engine::Diagnostic>& diags, bool allow_wait) {
  const auto declaration = rec.declared_destructor == EntityId::none
                               ? destructor_declarations_.end()
                               : destructor_declarations_.find(rec.declared_destructor);
  for (const sema::BaseRec& edge : rec.bases) {
    const sema::ClassRec* base = classes_.find(edge.cls);
    if (!base || !base->virtual_destructor) continue;
    const bool unusable = !rec.destructor_usable || !base->destructor_usable;
    const bool unknown = !base->destructor_noexcept || (!deferred_exception && !rec.destructor_noexcept);
    // A class completed early inside an enclosing class waits for that class's completion.
    if (!unusable && unknown && allow_wait &&
        (destructor_noexcept_deferred(edge.cls, *base) || (!deferred_exception && destructor_noexcept_deferred(cls, rec))))
      return false;
    if (unusable || unknown || (!deferred_exception && *base->destructor_noexcept && !*rec.destructor_noexcept)) {
      auto at = engine::Loc{std::to_underlying(id(item)), 0};
      if (declaration != destructor_declarations_.end())
        if (const auto member = member_decl(rec.declared_destructor))
          at = {std::to_underlying(member->item), declaration->second.at};
      const auto diag = unusable ? Diag::virtual_unusable_destructor
                      : unknown ? Diag::virtual_destructor_noexcept : Diag::virtual_override_noexcept;
      diags.push_back({at, sema::diag_id(diag), {}});
      break;
    }
  }
  return true;
}

void Program::bind_special_member_exception(EntityId cls, sema::ClassRec& rec, Result<ast::ClassDef>& out, EntityId entity) {
  auto tokens = special_member_exception_tokens_.extract(entity);
  if (tokens.empty()) return;
  auto* completion = class_completion(cls);
  struct EndException {
    ClassCompletion* completion;
    EntityId entity;
    ~EndException() {
      if (completion) completion->active_exceptions.erase(entity);
    }
  } end_exception{completion, entity};
  if (completion) completion->active_exceptions.insert(entity);
  ast::Builder b(w_->ins, &arena_);
  auto slot = special_member_exception_types_.try_emplace(entity, std::nullopt).first;
  const DeclId decl = member_decls_.at(std::to_underlying(entity));
  const u32 item = index(decl.item);
  const auto& it = items_->items[item];
  const auto& cell = item_cells_[item]->value;
  const auto d = w_->ins.seqs.at(cell.decls, ast::number_of(decl.ord));
  AtItem q(*this, item, false);
  q.completing_class = cls;
  q.special_member_exception = true;
  sema::Sema s(*w_, b, q, out.diags, decl.item, 0);
  s.current_class = cls;
  const bool destructor = (d.flags & sema::decl_flag::destructor) != 0;
  if (destructor) s.current_function = entity;
  s.this_type = this_type(d);
  s.push_scope();
  for (const auto& param : w_->ins.seqs.elements(d.params))
    if (param.name != s.no_name())
      s.declare_local(param.name, param.type, sema::local_flag::parameter, 0, false);
  const auto [begin, end] = tokens.mapped();
  Parser p(*r_, it.begin, end, s);
  p.set_questions(q);
  p.seek(begin);
  Parser::Suffix spec;
  bool ok = true;
  bool nonthrowing = false;
  const auto before = s.diag_count();
  try {
    p.exception_specifier(spec, ok);
    nonthrowing = ok && p.noexcept_value(spec.noexcept_condition, ok);
  } catch (const TooDeep&) {
    return;
  }
  if (!ok || q.failed_class_completion_dependency || (destructor && s.has_error_since(before))) return;
  if (!nonthrowing) {
    if (auto ov = overridden_virtuals_.find(entity); ov != overridden_virtuals_.end()) {
      if (const auto base_decl = member_decl(ov->second)) {
        if (const auto bd = decl_sema(*base_decl); bd && w_->types.rec(bd->type).fn_noexcept) {
          s.diag(begin - it.begin, Diag::virtual_override_noexcept);
          return;
        }
      }
    }
    if (destructor && rec.virtual_destructor) {
      for (const sema::BaseRec& edge : rec.bases) {
        const sema::ClassRec* base = classes_.find(edge.cls);
        if (base && base->virtual_destructor && base->destructor_noexcept == true) {
          s.diag(begin - it.begin, Diag::virtual_override_noexcept);
          return;
        }
      }
    }
  }
  const auto signature = w_->types.rec(d.type);
  const QualType resolved = w_->types.function(signature.inner, signature.params, signature.variadic,
                                               signature.linkage, signature.fn_cv, signature.fn_ref, nonthrowing);
  slot->second = resolved;
  for (auto& member : rec.members)
    if (member.entity == entity) member.type = resolved;
  if (auto dc = defaulted_constructors_.find(entity); dc != defaulted_constructors_.end())
    dc->second.definition.decl.type = resolved;
  if (auto ca = copy_assignments_.find(entity); ca != copy_assignments_.end())
    ca->second.definition.decl.type = resolved;
  if (destructor) rec.destructor_noexcept = nonthrowing;
  out.demands.insert(out.demands.end(), s.demands.begin(), s.demands.end());
}

// An exception specification is a complete-class context ([class.mem.general]). Check the written
// expression with the template still unbound, before any specialization needs its value.
void Program::check_member_exception_patterns(EntityId cls, const sema::ClassRec& rec, Result<ast::ClassDef>& out) {
  ast::Builder b(w_->ins, &arena_);
  for (const auto& member : rec.members) {
    const auto specification = member_exceptions_.find(member.entity);
    if (specification == member_exceptions_.end() || !specification->second.condition_tokens) continue;
    const auto item = specification->second.item;
    const auto tokens = *specification->second.condition_tokens;
    if (member_exception_patterns_.contains(item)) continue;
    const auto written = member_decl(member.entity);
    const auto decl = written ? decl_sema(*written) : std::nullopt;
    if (!decl) continue;
    const u32 item_begin = items_->items[item].begin;
    AtItem source(*this, item, false);
    source.completing_class = cls;
    sema::Sema replay(*w_, b, source, out.diags, id(item), 0);
    replay.exception_type_traits = sema::Sema::ExceptionTypeTraits::checking_pattern;
    replay.current_class = cls;
    replay.current_function = member.entity;
    replay.this_type = this_type(*decl);
    replay.template_scopes = enclosing_heads(item);
    replay.template_scopes.push_back(w_->ins.seqs.elements(decl->template_params));
    replay.push_scope();
    const auto before = replay.diag_count();
    for (const auto& param : w_->ins.seqs.elements(decl->params))
      if (param.name != replay.no_name())
        replay.declare_local(param.name, param.type, sema::local_flag::parameter, 0, false);
    Parser parser(*r_, item_begin, tokens.second, replay);
    parser.set_questions(source);
    parser.seek(tokens.first);
    Parser::Suffix exception;
    bool ok = true;
    try {
      parser.exception_specifier(exception, ok);
      if (ok && exception.noexcept_condition && !replay.dependent(*exception.noexcept_condition))
        parser.noexcept_value(exception.noexcept_condition, ok);
    } catch (const TooDeep&) {
      ok = false;
    }
    if (!ok || !parser.at_end() || replay.has_error_since(before)) {
      member_exception_patterns_.emplace(item, std::nullopt);
      continue;
    }
    member_exception_patterns_.emplace(item, MemberExceptionPattern{
        std::move(replay.dependent_calls), std::move(replay.expansions),
        replay.exception_type_traits == sema::Sema::ExceptionTypeTraits::dependent});
    out.demands.insert(out.demands.end(), replay.demands.begin(), replay.demands.end());
  }
}

// A namespace-scope function template's deferred condition, analysed in its definition as a
// member template's is (`check_member_exception_patterns`): what does not depend on the template's
// parameters is checked here, and its dependent calls and pack expansions are kept for the
// specializations' replays ([temp.res], [temp.dep.candidate], [temp.variadic]).
void Program::check_function_exception_pattern(EntityId entity, std::vector<ast::TemplateParamSema> head,
                                               std::span<const ast::ParamSema> params, u32 item, sema::Sema& caller) {
  const auto specification = member_exceptions_.find(entity);
  if (specification == member_exceptions_.end() || !specification->second.condition_tokens) return;
  if (member_exception_patterns_.contains(item)) return;
  const auto tokens = *specification->second.condition_tokens;
  const u32 item_begin = items_->items[item].begin;
  AtItem source(*this, item, false);
  sema::Sema replay(*w_, caller.builder(), source, caller.diagnostics(), id(item), 0);
  replay.exception_type_traits = sema::Sema::ExceptionTypeTraits::checking_pattern;
  replay.current_function = entity;
  replay.template_scopes = enclosing_heads(item);
  replay.template_scopes.push_back(std::move(head));
  replay.push_scope();
  const auto before = replay.diag_count();
  for (const auto& param : params)
    if (param.name != replay.no_name())
      replay.declare_local(param.name, param.type, sema::local_flag::parameter, 0, false);
  Parser parser(*r_, item_begin, tokens.second, replay);
  parser.set_questions(source);
  parser.seek(tokens.first);
  Parser::Suffix exception;
  bool ok = true;
  std::optional<bool> nonthrowing;
  try {
    parser.exception_specifier(exception, ok);
    if (ok && exception.noexcept_condition && !replay.dependent(*exception.noexcept_condition))
      nonthrowing = parser.noexcept_value(exception.noexcept_condition, ok);
  } catch (const TooDeep&) {
    ok = false;
  }
  if (!ok || !parser.at_end() || replay.has_error_since(before)) {
    member_exception_patterns_.emplace(item, std::nullopt);
    return;
  }
  member_exception_patterns_.emplace(item, MemberExceptionPattern{
      std::move(replay.dependent_calls), std::move(replay.expansions),
      replay.exception_type_traits == sema::Sema::ExceptionTypeTraits::dependent, nonthrowing});
  caller.demands.insert(caller.demands.end(), replay.demands.begin(), replay.demands.end());
}

// [class.mem.general]: validate the initializer with the full member set and its original
// lexical prefix. For a class template, [temp.res] checks the unbound pattern. [temp.inst]
// leaves dependent defaults for an initialization that selects them.
void Program::check_default_member_initializers(const sema::ClassRec& rec, Result<ast::ClassDef>& out) {
  ast::Builder builder(w_->ins, &arena_);
  for (const auto& field : rec.fields) {
    auto written = dmis_.find(std::to_underlying(field.entity));
    if (written == dmis_.end()) continue;
    Dmi& dmi = written->second;
    AtItem source(*this, dmi.item, false);
    source.checking_default_member = true;
    sema::Sema caller(*w_, builder, source, out.diags, id(dmi.item), 0);
    const std::size_t before = caller.diag_count();
    try {
      source.replay_default_member(caller, field.entity, EntityId::none);
    } catch (const TooDeep&) {
      // The parser already diagnosed excessive nesting.
    }
    // Implementation limits in a nested initializer belong to the initialization that uses it.
    const auto unsupported = sema::diag_id(Diag::not_supported);
    const auto discarded = std::remove_if(out.diags.begin() + before, out.diags.end(), [&](const auto& diagnostic) {
      return diagnostic.id == unsupported;
    });
    out.diags.erase(discarded, out.diags.end());
    dmi.invalid = caller.has_error_since(before);
    if (!dmi.invalid) out.demands.insert(out.demands.end(), caller.demands.begin(), caller.demands.end());
  }
}

NodeId Program::resolve_member_default(ClassCompletion& completion, EntityId function, PendingMemberDefault& pending,
                                      sema::Sema* caller, u32 at) {
  if (pending.state == ReplayState::active) {
    if (caller) caller->diag(at, Diag::default_arg_recursive);
    pending.state = ReplayState::finished;
    return NodeId::none;
  }
  if (pending.state == ReplayState::pending) {
    pending.state = ReplayState::active;
    auto* target = completion.target(pending.cls);
    auto& out = target ? *target->out : completion.out;
    const NodeId result = bind_member_default(pending.cls, function, pending.parameter, pending.tokens, out);
    if (pending.state == ReplayState::active) pending.result = result;
    pending.state = ReplayState::finished;
  }
  return pending.result;
}

void Program::bind_member_defaults(EntityId cls, sema::ClassRec& rec, Result<ast::ClassDef>& out,
                                  ClassCompletion* completion) {
  for (sema::MemberDeclRec& member : rec.members) {
    auto tokens = member_default_tokens_.extract(member.entity);
    if (tokens.empty()) continue;
    member.defaults.resize(tokens.mapped().size(), NodeId::none);
    for (std::size_t i = 0; i < tokens.mapped().size(); ++i) {
      if (const auto& written = tokens.mapped()[i]) {
        if (completion) {
          auto& pending = completion->defaults.at({member.entity, written->first});
          resolve_member_default(*completion, member.entity, pending, nullptr, 0);
        } else {
          member.defaults[i] = bind_member_default(cls, member.entity, i, *written, out);
        }
      }
    }
  }
}

void Program::pend_member_defaults(sema::ClassRec& rec) {
  const ast::ExprInfo info{w_->types.builtin(sema::Builtin::dependent), ast::ValueCategory::prvalue,
                           sema::expr_flag::dependent};
  const NodeId expression = w_->ins.intern(ast::Dependent{info, {}}, 0);
  const auto calls = w_->ins.intern_seq(std::span<const u32>{});
  for (sema::MemberDeclRec& member : rec.members) {
    auto tokens = member_default_tokens_.extract(member.entity);
    if (tokens.empty()) continue;
    const auto decl = member_decls_.at(std::to_underlying(member.entity));
    const u32 item_begin = items_->items[index(decl.item)].begin;
    member.defaults.assign(tokens.mapped().size(), NodeId::none);
    for (std::size_t i = 0; i < tokens.mapped().size(); ++i)
      if (const auto& written = tokens.mapped()[i])
        member.defaults[i] = w_->ins.intern(ast::DefaultArg{info, {expression, 0}, decl.item, written->first - item_begin,
                                                           written->second - item_begin, calls}, 0);
  }
}

NodeId Program::bind_member_default(EntityId cls, EntityId function, std::size_t parameter, std::pair<u32, u32> tokens,
                                  Result<ast::ClassDef>& out) {
  const auto decl = member_decls_.at(std::to_underlying(function));
  const u32 item = index(decl.item);
  const auto& it = items_->items[item];
  const auto& cell = item_cells_[item]->value;
  const auto declaration = w_->ins.seqs.at(cell.decls, ast::number_of(decl.ord));
  const auto params = w_->ins.seqs.elements(declaration.params);
  const auto [begin, end] = tokens;
  AtItem q(*this, item, false);
  q.completing_class = cls;
  q.class_default_argument_start = begin;
  ast::Builder b(w_->ins, &arena_);
  sema::Sema s(*w_, b, q, out.diags, decl.item, 0);
  s.current_class = cls;
  // A class template's definition checks the default unbound ([temp.res]); what depends on
  // its parameters waits for the call that uses it.
  s.template_scopes = enclosing_heads(item);
  if (const auto head = w_->ins.seqs.elements(declaration.template_params); !head.empty()) s.template_scopes.push_back(head);
  if (s.template_scopes.empty()) {
    // [dcl.fct.default]: lookup uses the complete class and each default owns TU-local closures.
    const auto discriminator = ast::mix(ast::mix(ast::seed("ycxx.parse.member-default-closure"), w_->ins.items.fp(decl.item)),
                                        u64(begin - it.begin));
    s.closure_owner = sema::Sema::ClosureOwner{cls, ast::Linkage::internal, discriminator};
    s.declaration_part = true;
  }
  s.push_scope();
  for (const auto& param : std::span(params).first(parameter + 1))
    s.declare_local(param.name, param.type, sema::local_flag::parameter | sema::local_flag::default_argument_parameter, 0, false);
  Parser p(*r_, it.begin, end, s);
  p.set_questions(q);
  p.seek(begin);
  const auto before = s.diag_count();
  NodeId arg;
  try {
    arg = p.default_argument(params[parameter].type);
  } catch (const TooDeep&) {
    return NodeId::none;
  }
  if (q.failed_class_completion_dependency || arg == NodeId::none || !p.at_end()) {
    if (!q.failed_class_completion_dependency && s.diag_count() == before) {
      if (p.at_end()) s.diag(p.pos(), Diag::expected_expression);
      else s.diag(p.pos(), Diag::unexpected_token, p.kind());
    }
    return NodeId::none;
  }
  out.demands.insert(out.demands.end(), s.demands.begin(), s.demands.end());
  if (!s.closures.empty() && !s.has_error_since(before))
    replayed_closures(b.commit(b.seq(std::span<const ast::ClosureDef>(s.closures))), item);
  return b.commit(ast::Child{arg, 0}).id;
}

// ---------------------------------------------------------------- constraint satisfaction

// An atomic constraint's expression analysed for its satisfaction ([temp.constr.atomic]/3): its
// tokens read again in the item that contains them, with the atom's parameter mapping bound, its
// diagnostics in a sink of its own. Fable's decision on #88 step 6: an error there means the
// substitution failed, so the atom is not satisfied; a compiler limitation is a hard error, never
// an unsatisfied constraint; a well-formed result that is not a constant of type bool is a hard
// error. What it instantiates keeps its own diagnostics in its own cell.
class AtomAnalysis {
public:
  // `explicit_specifier`: the atom is an explicit-specifier's condition ([dcl.fct.spec]), contextually
  // converted to bool, whose substitution failure fails deduction rather than being false.
  AtomAnalysis(Program& p, const ast::VAtom& a, u32 point, std::optional<bool> fold, bool explicit_specifier = false)
      : p_(&p), k_(p.index(a.item)), it_(&p.items().items[k_]), b_(p.world().ins, &p.arena_), q_(p, k_, false),
        s_(p.world(), b_, q_, sink_, a.item, a.begin), ps_(p.region(), it_->begin + a.begin, it_->begin + a.end, s_),
        atom_(a), fold_(fold), explicit_specifier_(explicit_specifier) {
    ps_.set_questions(q_);
    q_.at_point = point;
    q_.satisfying_atom = true;
    q_.instantiation_calls = p.world().ins.seqs.elements(a.calls);
  }

  // Satisfied or not. An empty result means the initializer already reported a hard error.
  // `substitution_failed`, if given, is set when the expression is invalid for the mapping.
  std::optional<bool> run(std::vector<engine::Diagnostic>& hard, bool* substitution_failed = nullptr);
  auto release_requirement_failure() { return std::move(ps_.failed_requirement); }
  std::vector<engine::DiagnosticNote> release_constraint_bindings() {
    return evaluated_false_ ? std::move(binding_notes_) : std::vector<engine::DiagnosticNote>{};
  }
  std::optional<engine::DiagnosticNote> integer_comparison_failure(engine::DiagnosticRange written);

private:
  // An explicit-specifier's condition with the arguments substituted ([dcl.fct.spec]). Where it
  // is not a contextually converted constant expression of type bool (narrowing, not constant,
  // not convertible), the substituted specifier is invalid and deduction fails
  // ([temp.deduct.general]/8). A limit of ycxx's stays a hard error.
  std::optional<bool> explicit_value(Ex e, std::vector<engine::Diagnostic>& hard, bool* substitution_failed) {
    const std::size_t before = sink_.size();
    bool dependent = false;
    auto value = ps_.explicit_condition_value(e, dependent);
    bool limited = false;
    for (std::size_t i = before; i < sink_.size(); ++i)
      if (sema::survives_substitution(sink_[i].id)) {
        hard.push_back(sink_[i]);
        limited = true;
      }
    if (value && sink_.size() == before) return value;
    if (!limited && substitution_failed) *substitution_failed = true;
    return false;
  }

  Program* p_;
  u32 k_;
  const items::Item* it_;
  std::vector<engine::Diagnostic> sink_;
  ast::Builder b_;
  AtItem q_;
  sema::Sema s_;
  Parser ps_;
  ast::VAtom atom_;
  std::optional<bool> fold_;
  std::vector<sema::Expansion> expansions_;
  std::vector<engine::DiagnosticNote> binding_notes_;
  std::optional<interp::FailedIntegerComparison> comparison_;
  bool evaluated_false_ = false;
  bool explicit_specifier_ = false;
};

std::optional<bool> Program::atom_satisfied(ConstId c, u32 point) {
  const u32 key = std::to_underlying(c);
  if (auto it = atoms_.find(key); it != atoms_.end()) return it->second;
  sema::Templates t = templates();
  if (t.constraint_dependent(c)) return std::nullopt;
  const auto fold = w_->ins.values.is<ast::VFoldConstraint>(c)
                         ? std::optional(w_->ins.values.get<ast::VFoldConstraint>(c))
                         : std::nullopt;
  const ConstId expression = fold ? fold->expression : c;
  const auto atom = w_->ins.values.get<ast::VAtom>(expression);
  // An atom of the item being analysed is checked once its analysis is done: its head is not
  // known before ([temp.constr.decl] constraints are checked where they are used).
  if (std::ranges::contains(running_, index(atom.item))) return std::nullopt;
  atoms_[key] = true;  // its own evaluation asks for itself only through a cycle, which [temp.constr.atomic] does not satisfy
  std::vector<engine::Diagnostic> hard;
  AtomAnalysis analysis(*this, atom, point, fold ? std::optional(fold->op == 1) : std::nullopt);
  auto r = analysis.run(hard);
  if (r == false && hard.empty()) {
    auto& notes = constraint_failures_[c];
    const auto& item = items_->items[index(atom.item)];
    if (item.begin + atom.begin < item.end && !item.names.empty()) {
      const auto& declared = item.names.front();
      const auto name_token = item.begin + declared.offset;
      const auto mappings = w_->ins.seqs.elements(atom.mapping);
      if (name_token > item.begin && name_token < item.end && r_->tokens[name_token - 1].kind == Tk::kw_concept &&
          mappings.size() == 1 && mappings.front() != ConstId::none) {
        const auto bound = t.mapping_arg(mappings.front());
        if (bound.kind == ast::TemplateArgKind::type) {
          const auto name = w_->ins.names.intern(declared.name);
          notes.push_back({engine::DiagnosticRange{{std::to_underlying(atom.item), declared.offset}, 1},
                           sema::diag_id(Diag::concept_failed),
                           {{std::to_underlying(bound.type), w_->types.fp(bound.type)},
                            {std::to_underlying(name), w_->ins.names.fp(name)}}});
        }
      }
    }
    const engine::DiagnosticRange written{{std::to_underlying(atom.item), atom.begin}, atom.end - atom.begin};
    for (auto& binding : analysis.release_constraint_bindings()) {
      binding.range = written;
      notes.push_back(std::move(binding));
    }
    if (auto requirement = analysis.release_requirement_failure()) {
      notes.push_back(std::move(*requirement));
    } else if (auto comparison = analysis.integer_comparison_failure(written)) {
      notes.push_back(std::move(*comparison));
    } else notes.push_back({written, sema::diag_id(Diag::constraint_false), {}});
  }
  if (!r || !hard.empty()) atom_errors_.insert(key);
  // A limit met in the atom's tokens may have been met already where they were first analysed.
  const std::vector<engine::Diagnostic>& seen = item_sema(index(atom.item)).diags;
  for (engine::Diagnostic& d : hard)
    if (!std::ranges::contains(end_diags_, d) && !std::ranges::contains(seen, d)) end_diags_.push_back(std::move(d));
  atoms_[key] = r.value_or(false);
  return atoms_[key];
}

std::optional<engine::Loc> Program::diagnostic_declaration(EntityId entity, std::optional<QualType> type, u32 before) {
  const auto declaration = [&](EntityId candidate) -> std::optional<engine::Loc> {
    if (!type)
      if (const auto member = member_decl(candidate)) {
        const auto& names = items_->items[index(member->item)].names;
        const auto token = std::ranges::find(names, ast::number_of(member->ord), &items::DeclName::ordinal);
        if (token != names.end()) return engine::Loc{std::to_underlying(member->item), token->offset};
      }

    const auto entry = decls_.find(std::to_underlying(candidate));
    if (entry == decls_.end()) return std::nullopt;
    const auto spelling = w_->ins.names.spelling(w_->entities.rec(candidate).name);
    for (const auto& [idx, indexed] : entry->second) {
      if (idx >= before || (type && indexed.type != *type)) continue;
      const auto& names = items_->items[idx].names;
      // The declaration ordinal links the semantic record to the corresponding skeleton name.
      // Only consult committed records here: forming a diagnostic must not analyze another item.
      if (const auto* analysed = analysed_item(idx)) {
        const auto decls = analysed->decls;
        for (const auto& name : names) {
          if (name.ordinal >= w_->ins.seqs.size(decls)) continue;
          const auto& written = w_->ins.seqs.at(decls, name.ordinal);
          if (written.entity == indexed.entity && (!type || written.type == *type))
            return engine::Loc{std::to_underlying(id(idx)), name.offset};
        }
      }
      const auto token = std::ranges::find(names, spelling, &items::DeclName::name);
      if (token != names.end() && std::ranges::find(std::next(token), names.end(), spelling, &items::DeclName::name) == names.end())
        return engine::Loc{std::to_underlying(id(idx)), token->offset};
    }
    return std::nullopt;
  };
  if (auto location = declaration(entity)) return location;
  const auto pattern = w_->entities.rec(entity).templ;
  return pattern == EntityId::none ? std::nullopt : declaration(pattern);
}

std::span<const engine::DiagnosticNote> Program::constraint_failure(ConstId c) {
  if (const auto saved = constraint_failures_.find(c); saved != constraint_failures_.end()) return saved->second;
  if (w_->ins.values.is<ast::VBoundConstraint>(c)) {
    const auto resolved = bound_satisfaction_.find(c);
    return resolved != bound_satisfaction_.end() && resolved->second ? constraint_failure(*resolved->second)
                                                                     : std::span<const engine::DiagnosticNote>{};
  }
  if (w_->ins.values.is<ast::VConstraint>(c))
    for (ConstId operand : w_->ins.seqs.elements(w_->ins.values.get<ast::VConstraint>(c).operands))
      if (auto notes = constraint_failure(operand); !notes.empty()) return notes;
  return {};
}

std::optional<bool> Program::explicit_value(ConstId c, u32 point) {
  const u32 key = std::to_underlying(c);
  if (auto it = explicit_atoms_.find(key); it != explicit_atoms_.end()) return it->second;
  // Still dependent, or of the item being analysed: its specializations decide.
  if (templates().constraint_dependent(c) ||
      std::ranges::contains(running_, index(w_->ins.values.get<ast::VAtom>(c).item))) return false;
  // A condition that asks for itself leaves the candidate out while it is evaluated, as a
  // failed deduction ([temp.inst]: its own value is not known yet).
  explicit_atoms_[key] = std::nullopt;
  std::vector<engine::Diagnostic> hard;
  bool substitution_failed = false;
  auto r = AtomAnalysis(*this, w_->ins.values.get<ast::VAtom>(c), point, std::nullopt,
                        /*explicit_specifier=*/true).run(hard, &substitution_failed);
  const std::vector<engine::Diagnostic>& seen = item_sema(index(w_->ins.values.get<ast::VAtom>(c).item)).diags;
  for (engine::Diagnostic& d : hard)
    if (!std::ranges::contains(end_diags_, d) && !std::ranges::contains(seen, d)) end_diags_.push_back(std::move(d));
  std::optional<bool> value = substitution_failed && hard.empty() ? std::nullopt : std::optional(r.value_or(false));
  explicit_atoms_[key] = value;
  return value;
}

bool Program::member_value(EntityId e, MemberDemand demand) {
  const u32 key = std::to_underlying(e);
  auto it = lazy_members_.find(key);
  if (it == lazy_members_.end() || it->second.state == LazyMember::State::running) return true;
  const auto demand_key = std::pair(e, demand);
  if (it->second.dependent_layout) {
    // Each demand has its own completeness context, even if another query in the group already
    // reached this member. One successful definition supplies its ordinary specialization identity.
    if (auto checked = member_layout_demands_.find(demand_key); checked != member_layout_demands_.end()) return checked->second;
  } else if (it->second.state == LazyMember::State::done) {
    return !member_failed(e);
  }
  it->second.state = LazyMember::State::running;  // a use in its own initializer finds no value
  LazyMember m = it->second;
  // [temp.inst]/16: initializers instantiated through each other are limited as classes are; past
  // the limit, reported once, nothing more is instantiated.
  if (depth_reported_ || members_running_ >= instantiation_limit) {
    if (!depth_reported_)
      end_diags_.push_back({engine::Loc{std::to_underlying(id(m.item)), 0}, sema::diag_id(sema::Diag::instantiation_depth),
                            {engine::diag_arg(instantiation_limit)}});
    depth_reported_ = true;
    lazy_members_.at(key).state = LazyMember::State::done;
    return false;
  }
  ++members_running_;
  const auto layout_demand = m.dependent_layout ? std::optional(demand) : std::nullopt;
  ItemAnalysis analysis(*this, m.item, m.inst, m.ordinal, layout_demand);
  Result<ast::ItemSema> r = analysis.run();
  --members_running_;
  if (sema::no_errors(r.diags)) {
    if (!lazy_members_.at(key).initializer) {
      lazy_members_.at(key).initializer = member_initializers_.size();
      member_initializers_.push_back({e, m.item, r.value.closures, std::move(r.demands)});
    }
    for (const auto& closure : w_->ins.seqs.elements(r.value.closures))
      for (EntityId f : {closure.call, closure.invoker, closure.conversion})
        if (f != EntityId::none) declaration_closures_.at(std::to_underlying(f)).lazy_member = e;
  }
  // What the template's definition diagnosed it says once, there.
  const auto& pattern_diags = item_sema(m.item).diags;
  if (sema::no_errors(pattern_diags))
    for (engine::Diagnostic& d : r.diags)
      if (!std::ranges::contains(pattern_diags, d) && !std::ranges::contains(end_diags_, d))
        end_diags_.push_back(std::move(d));
  lazy_members_.at(key).state = LazyMember::State::done;
  const bool ready = m.dependent_layout ? analysis.has_member_initial_value() : !member_failed(e);
  if (m.dependent_layout) member_layout_demands_.emplace(demand_key, ready);
  return ready;
}

bool Program::require_enum_definition(EntityId e, u32 point) {
  const auto found = scoped_enum_definitions_.find(e);
  if (found == scoped_enum_definitions_.end()) return true;
  auto& [item, state] = found->second;
  using State = ScopedEnumDefinition::State;
  if (state != State::pending) return state != State::failed;
  const auto& pattern = item_sema(item);
  if (!sema::no_errors(pattern.diags) || too_deep(scoped_enum_depth_, item)) {
    state = State::failed;
    return false;
  }
  const EntityId owner = w_->entities.rec(e).scope;
  state = State::running;
  ++scoped_enum_depth_;
  const auto& args = class_args_.at(std::to_underlying(owner));
  auto result = ItemAnalysis(*this, item, ClassInstantiation{owner, args, point}).replay_scoped_enum(e);
  --scoped_enum_depth_;
  state = classes_.find_enum(e)->defined ? State::complete : State::failed;
  for (auto& diag : result.diags)
    if (!std::ranges::contains(pattern.diags, diag) && !std::ranges::contains(end_diags_, diag))
      end_diags_.push_back(std::move(diag));
  return state == State::complete;
}

// ---------------------------------------------------------------- analyze_body

class BodyAnalysis {
public:
  // `inst` analyses the body as an instantiation of the function template the item defines
  // (ast.md §6.4 as amended by #88): with the specialization's declaration, and the template
  // arguments bound to the template's parameters.
  // `generic` analyses only a generic lambda's body in the item's, as a specialization of its
  // function call operator (docs/design/closures.md, decision 11).
  BodyAnalysis(Program& p, u32 item, std::optional<Program::Instantiation> inst = std::nullopt,
               std::optional<Program::GenericInst> generic = std::nullopt)
      : generic_(std::move(generic)), p_(&p), k_(item), it_(&p.items().items[item]), b_(p.world().ins, &p.arena_),
        q_(inst ? std::unique_ptr<sema::Questions>(std::make_unique<AtInstantiation>(p, item))
                : std::unique_ptr<sema::Questions>(std::make_unique<AtItem>(p, item, !generic_ || !generic_->g.part))),
        s_(p.world(), b_, *q_, out_.diags, p.id(item), begin()),
        ps_(p.region(), it_->begin + begin(), generic_ && generic_->g.part ? it_->end : it_->body_end, s_), inst_(std::move(inst)) {
    ps_.set_questions(*q_);
    ps_.body = true;
    ps_.in_typedef_linkage_class = p.typedef_linkage_class(it_->parent, /*only_member_classes=*/false);
    at_ = inst_ ? &static_cast<AtInstantiation&>(*q_).pattern_context() : &static_cast<AtItem&>(*q_);
    // A class-specifier in the body: a local class ([class.local]).
    ps_.define_class = [this](u32 index) {
      return p_->define_local_class(k_, index, s_, index - (it_->begin + begin()));
    };
    ps_.define_enum = [this](u32 index) {
      return p_->define_local_enum(k_, index, s_, index - (it_->begin + begin()));
    };
    ps_.declare_class = [this](NameId n, Tk key, u32 at) { return p_->declare_local_class(s_, n, key, at); };
    if (!inst_ && generic_) static_cast<AtItem&>(*q_).generic_at_end = true;
  }

  bool escalated_immediate() const { return s_.escalated_immediate; }

  Result<ast::BodySema> run() {
    try {
      return analyse();
    } catch (const TooDeep&) {
      // Diagnosed: the body fails, its scopes unwound with the parse; it holds nothing.
      std::vector<sema::Expansion> none;
      out_.value = b_.commit(ast::BodySema{NodeId::none, b_.seq(std::span<const ast::LocalRec>{}), expansion_list(b_, none),
                                           b_.seq(std::span<const u32>{}), QualType{}, 0,
                                           b_.seq(std::span<const ast::ClosureDef>{})});
      out_.demands.clear();
      return std::move(out_);
    }
  }

  Result<ast::BodySema> analyse();

  // [class.spaceship]/3: the implicit definition of a defaulted three-way comparison that is not
  // deleted. Each subobject's comparison `vi`, converted to R, is returned when `vi != 0`;
  // otherwise `static_cast<R>(std::strong_ordering::equal)`:
  //   { R v0 = x0 <=> y0; if (v0 != 0) return v0; …; return R(std::strong_ordering::equal); }
  Ex defaulted_three_way_body(const ast::DeclSema& f, std::span<const u32> params) {
    const auto operands = p_->comparison_operands(s_, f, params);
    if (!operands) return {};
    const auto parts = p_->defaulted_three_way(s_, operands->cls, operands->x, operands->y, s_.types().rec(f.type).inner);
    if (!parts) return {};
    // A deduced return type is the comparison category ([class.spaceship]/2).
    if (s_.deduces_return() && !s_.deduce_return(&parts->equal, 0)) return {};
    std::vector<ast::Child> statements;
    for (const auto& part : parts->subobjects) {
      if (!part.return_value.ok()) return {};
      const auto decl = b_.list(std::vector<ast::Child>{sema::Sema::at(part.variable, 0)});
      statements.push_back(sema::Sema::at(s_.node(ast::DeclStmt{decl}, 0, 0), 0));
      const Ex ret = s_.node(ast::Return{sema::Sema::at(part.return_value, 0)}, 0, 0);
      statements.push_back(sema::Sema::at(
          s_.node(ast::If{{}, sema::Sema::at(part.unequal, 0), sema::Sema::at(ret, 0), {}}, 0, 0), 0));
    }
    statements.push_back(sema::Sema::at(s_.node(ast::Return{sema::Sema::at(parts->equal, 0)}, 0, 0), 0));
    return s_.node(ast::Compound{b_.list(statements)}, 0, 0);
  }

  // [class.default.ctor]/4: the implicitly defined default constructor of a dynamic class
  // initializes as a user-written one with no ctor-initializer and an empty body would. Its
  // default member initializers are analysed here, in the complete class (#309).
  // The default constructor defaulted on its first declaration is defined the same way: its item is a
  // member of its class, whose head encloses it. The arguments of a specialization are bound.
  // An inheriting constructor initializes the selected base from its parameters
  // ([class.inhctor.init]).
  Result<ast::BodySema> implicit_default_constructor(const ast::DeclSema& ctor);

  // A generic lambda's body as its operator's specialization: the enclosing function's constants
  // it names are this context's locals; the closure's frame, the head's arguments and the
  // parameters come from `open_generic`. The tree's root is at the lambda's `{`.
  Result<ast::BodySema> generic_body();

  // Whether the body is a template's definition, not an instantiation of it.
  bool templated_pattern() {
    if (inst_) return false;
    const ast::ItemSema& is = p_->item_sema(k_).value;
    bool own = p_->world().ins.seqs.size(is.decls) > 0 && p_->world().ins.seqs.size(p_->world().ins.seqs.at(is.decls, 0).template_params) > 0;
    return own || !p_->enclosing_heads(k_).empty();
  }

  // A destructor's body ([class.dtor]/13): `body`, then its non-variant members destroyed, the last
  // first, then its direct nonvirtual bases, the last first, then its virtual bases in the reverse
  // of their inheritance graph order (a `DestroyMember` of field `~0u`). A base-object destructor
  // skips the virtual ones (#1780). A virtual destructor records its deallocation function,
  // except in a template's definition (`pattern`), whose instantiations select theirs.
  static Ex destructor_body(sema::Sema& s, EntityId cls, Ex body, bool pattern = false) {
    const sema::ClassRec& rec = s.classes().rec(cls);
    if (rec.union_) return body;
    std::vector<ast::Child> members;
    for (u32 i = u32(rec.fields.size()); i-- > 0;) {
      const sema::FieldRec& f = rec.fields[i];
      EntityId d = s.classes().destructor_of(f.type);
      if (d != EntityId::none) members.push_back({s.node(ast::DestroyMember{i, f.type, d}, body.end, body.end).id, 0});
    }
    const auto destroy_base = [&](EntityId base, bool virtual_) {
      QualType bt = s.types().class_type(base);
      EntityId d = s.classes().destructor_of(bt);
      if (d != EntityId::none)
        members.push_back({s.node(ast::DestroyMember{~0u, bt, d, u32(virtual_)}, body.end, body.end).id, 0});
    };
    for (std::size_t i = rec.bases.size(); i-- > 0;)
      if (!rec.bases[i].virtual_ || !rec.vbase_layout) destroy_base(rec.bases[i].cls, false);
    if (rec.vbase_layout)
      for (const EntityId base : rec.vbase_layout->construction_order | std::views::reverse) destroy_base(base, true);
    ast::Destructor destructor{sema::Sema::at(body, body.begin), s.builder().list(members)};
    // [class.dtor]/16: a virtual destructor's deallocation function, looked up as for `delete this`
    // in a nonvirtual destructor of its class: the class's own when its scope declares one.
    if (rec.virtual_destructor && !pattern) {
      const auto release = s.class_deallocation(cls, s.types().class_type(cls), body.begin);
      if (release && !*release) return {NodeId::none, body.begin, body.end};
      if (release) {
        destructor.deallocation = (*release)->function;
        destructor.deallocation_sized = (*release)->sized;
      }
    }
    return s.node(destructor, body.begin, body.end);
  }

private:
  // [class.base.init], [class.dtor]: these bodies potentially invoke the non-variant subobject
  // destructors, including those requiring no runtime cleanup.
  bool check_subobject_destructors(u32 at) {
    const auto& record = s_.classes().rec(s_.current_class);
    if (record.union_) return true;  // the constructor checks its selected variant separately
    return std::ranges::all_of(record.bases, [&](const sema::BaseRec& base) {
      return s_.check_destructor_access(s_.types().class_type(base.cls), at, Diag::base_unusable_destructor,
                                        /*base_subobject=*/true);
    }) && std::ranges::all_of(record.fields, [&](const sema::FieldRec& field) {
      // The class neither initializes nor destroys an anonymous union member as a whole
      // ([class.base.init]/9, [class.dtor]/13); its variant members are managed explicitly (#2135).
      return s_.anonymous_union_field(field) || s_.check_destructor_access(field.type, at);
    });
  }

  struct ConstructorInitializers {
    std::map<u32, Ex> subobjects;
    // By the unnamed member of an anonymous union: the variant member initialized, by its
    // index in the union ([class.union.anon], [class.base.init]/2).
    std::map<u32, std::pair<u32, Ex>> variants;
    std::optional<Ex> delegation;  // engaged even when a delegating initializer failed
    // A definition's mem-initializer named a dependent type: which bases it initializes is known
    // only in an instantiation, so none is default-initialized here.
    bool dependent_bases = false;
  };

  static u32 virtual_base_initializer_key(const sema::ClassRec& record, EntityId base) {
    const auto direct = std::ranges::find_if(record.bases, [&](const sema::BaseRec& b) {
      return b.virtual_ && b.cls == base;
    });
    if (direct != record.bases.end()) return u32(record.fields.size() + (direct - record.bases.begin()));
    const auto& bases = record.vbase_layout->virtual_bases;
    return u32(record.fields.size() + record.bases.size() + (std::ranges::find(bases, base) - bases.begin()));
  }

  // Skip an initializer after an error, leaving the next comma or body brace.
  void skip_mem_initializer() {
    if (ps_.is(Tk::l_paren)) {
      for (u32 n = ps_.past_parentheses(0); n > 0; --n) ps_.bump();
    } else if (ps_.is(Tk::l_brace)) {
      u32 depth = 0;
      do {
        if (ps_.is(Tk::l_brace)) ++depth;
        if (ps_.is(Tk::r_brace)) --depth;
        ps_.bump();
      } while (depth && !ps_.at_end());
    }
  }

  // mem-initializer-list ([class.base.init]): `: m(args), n{…}`, each subobject's initializer by
  // its position among the class's members and bases, or a sole delegating initializer.
  ConstructorInitializers mem_initializers();
  // A delegating initializer precedes the body. Other constructors initialize their direct bases in declaration
  // order, from their mem-initializers (keyed after the members) or default-initialized (a
  // `MemberInit` of field `~0u`); then every member in declaration order, from its
  // mem-initializer, its default member initializer, or default-initialized; then the compound
  // statement.
  Ex constructor_body(ConstructorInitializers inits, Ex body);

  // A default member initializer, analysed in this constructor (a complete-class context with
  // `this`, [class.mem.general]); the function's parameters are not in its scope.
  Ex member_initializer(const sema::FieldRec& f, const Program::Dmi& d) {
    if (d.invalid) return {};
    auto saved = s_.take_scopes();
    // `sub` rebinds the evaluator callbacks to itself; restore them before it goes away.
    auto evaluate = s_.constant_of;
    auto evaluate_immediate = s_.evaluate_immediate;
    const auto source = std::exchange(at_->initializer_source, d);
    Parser sub(p_->region(), d.begin, d.end, s_);
    sub.set_questions(*q_);
    Ex init = sub.member_initializer(f.type, d.braced, d.form);
    at_->initializer_source = source;
    s_.constant_of = std::move(evaluate);
    s_.evaluate_immediate = std::move(evaluate_immediate);
    s_.put_scopes(std::move(saved));
    return init;
  }

  // Where the part analysed begins in the item: the body's, or a generic lambda's declaration part.
  u32 begin() const { return generic_ && generic_->g.part ? generic_->g.part->begin : it_->body_begin - it_->begin; }

  std::optional<Program::GenericInst> generic_;
  Program* p_;
  u32 k_;
  const items::Item* it_;
  Result<ast::BodySema> out_;
  ast::Builder b_;
  std::unique_ptr<sema::Questions> q_;
  sema::Sema s_;
  Parser ps_;
  std::optional<Program::Instantiation> inst_;
  AtItem* at_ = nullptr;  // where unqualified lookup starts: the item's own context

  friend class Program;
};

// ---------------------------------------------------------------- special members ([special])

// The point a synthesized definition of class `cls` is analysed at: after its class, whose member
// declaration is `item`, or at the end of the unit for a specialization, whose arguments may be
// declared after its template ([temp.point]).
std::unique_ptr<sema::Questions> Program::synthesis_questions(EntityId cls, u32 item) {
  if (class_args_.contains(std::to_underlying(cls))) return std::make_unique<AtInstantiation>(*this, item);
  auto q = std::make_unique<AtItem>(*this, item, true);
  q->own_class_complete = true;
  return q;
}

// [class.copy.ctor]/7, [class.copy.assign]/2: whether the implicit copy constructor's or copy
// assignment operator's parameter is a reference to const.
bool Program::copy_takes_const(const sema::ClassRec& rec, bool assignment) const {
  const auto& types = w_->types;
  const auto takes_const = [&](QualType t) {
    t = types.canonical(types.innermost_array_element(t));
    if (!types.is_class(t)) return true;
    const auto* leaf = classes_.find(types.class_of(t));
    if (!leaf) return true;
    const QualType owner = sema::Types::unqualified(t);
    bool declared = false;
    for (const sema::MemberDeclRec& m : leaf->members) {
      const auto p = assignment ? assignment_parameter(m, owner) : copy_move_constructor_parameter(m, owner);
      if (!p || types.rec(*p).rvalue_ref) continue;
      if (!types.is_reference(*p) || sema::Types::is_const(types.canonical(types.referee(*p)))) return true;
      declared = true;
    }
    return !declared && (assignment || leaf->defaulted_copy_const);
  };
  return std::ranges::all_of(rec.bases, [&](const sema::BaseRec& b) { return takes_const(w_->types.class_type(b.cls)); }) &&
         std::ranges::all_of(rec.fields, [&](const sema::FieldRec& f) { return takes_const(f.type); });
}

// What the definition of `function`, a special member of `cls` of kind `kind`, is ([class.default.ctor],
// [class.copy.ctor], [class.copy.assign]): overload resolution selects each subobject's operation
// from the class's context. Deletion is the language's; `unsupported` is a limit of ycxx.
Program::Classified Program::classify_special_member(u32 item, EntityId cls, const sema::ClassRec& rec, EntityId function,
                                                     SpecialMember kind, bool const_source, std::optional<u32> point) {
  using enum sema::CopyState;
  using enum SpecialMember;
  auto& types = w_->types;
  const bool assignment = kind == copy_assignment || kind == move_assignment;
  const bool move = kind == move_constructor || kind == move_assignment;
  const bool initialization = kind == default_constructor;
  ast::Builder b(w_->ins, &arena_);
  std::vector<engine::Diagnostic> diags;
  AtItem q(*this, item, false);
  if (point) q.at_point = *point;
  else q.own_class_complete = true;  // its nested classes are, whatever the order of its members
  bool calls = false;
  bool nonthrowing = true;
  sema::Sema sm(*w_, b, q, diags, id(item), 0);
  sm.current_class = cls;
  sm.current_function = function;
  sm.completing_bases = rec.bases;
  const NameId source_name = w_->ins.names.intern("other");
  const NameId target_name = w_->ins.names.intern("object");
  // An lvalue or xvalue of type `t`, an object the operation uses.
  const auto object = [&](NameId name, QualType t, bool xvalue) {
    sm.declare_local(name, types.lvalue_ref(t), sema::local_flag::parameter, 0, false);
    const Ex e = sm.name_expr(name, 0, 0);
    return xvalue ? sm.static_cast_to(e, types.rvalue_ref(t), 0) : e;
  };
  const auto failure = [&](std::size_t before) {
    constexpr std::array invalid{
        Diag::no_viable_constructor, Diag::ambiguous_constructor, Diag::deleted_constructor, Diag::no_viable_function,
        Diag::ambiguous_call, Diag::class_deduction_ambiguous, Diag::deleted_function, Diag::private_member, Diag::protected_member,
        Diag::inaccessible_base, Diag::const_member_assign, Diag::const_member_call, Diag::not_assignable,
        Diag::bind_drops_qualifiers, Diag::bind_to_rvalue, Diag::no_conversion, Diag::object_unusable_destructor,
        Diag::base_unusable_destructor, Diag::closure_assignment, Diag::abstract_object};
    const bool language = diags.size() > before &&
        std::ranges::all_of(std::span(diags).subspan(before), [&](const engine::Diagnostic& d) {
          return std::ranges::any_of(invalid, [&](Diag k) { return d.id == sema::diag_id(k); });
        });
    return language ? deleted : unsupported;
  };
  const auto inspect = [&](QualType declared, bool base, bool mutable_) -> sema::CopyState {
    QualType t = types.canonical(declared);
    while (types.is_array(t)) t = types.canonical(types.add_cv(types.rec(t).inner, sema::Types::cv(t)));
    const auto r = types.rec(t);
    if (r.kind == sema::TypeKind::reference)
      return assignment || initialization || (!move && r.rvalue_ref) ? deleted : trivial;
    if (types.is_dependent(t)) return unsupported;
    const bool is_const = sema::Types::is_const(t);
    if (!types.is_class(t)) {
      if ((assignment || initialization) && is_const) return deleted;
      if (r.kind == sema::TypeKind::builtin && !w_->target[r.builtin].size) return unsupported;
      return assignment && types.is_member_pointer(t) ? unsupported : trivial;
    }
    const auto* leaf = classes_.find(types.class_of(t));
    if (!leaf || !leaf->defined) return unsupported;
    if (kind == move_constructor && classes_.implicit_move_differs(types.class_of(t))) return unsupported;
    // A call of a trivial member of the subobject's class.
    const auto trivial_member = [&](EntityId f) {
      const auto m = std::ranges::find(leaf->members, f, &sema::MemberDeclRec::entity);
      if (m == leaf->members.end() || !m->trivial_call) return false;
      calls = true;
      return true;
    };
    const auto destination = base && leaf->polymorphic ? sema::ConstructorDestination::polymorphic_base
                                                       : sema::ConstructorDestination::object;
    const std::size_t before = diags.size();
    sm.push_scope();
    Ex result;
    if (initialization) {
      if (sm.default_deleted(t) || (is_const && !sm.const_default_constructible(t))) {
        sm.pop_scope();
        return deleted;
      }
      result = destination == sema::ConstructorDestination::object
                   ? sm.default_init(t, 0, 0)
                   : sm.construct(t, {}, 0, 0, sema::Construction::default_init, destination);
    } else {
      const QualType from = const_source && !mutable_ ? types.add_cv(t, sema::Cv::const_) : t;
      const Ex source = object(source_name, from, move);
      result = assignment ? sm.assign(sema::Sema::AsgOp::assign, object(target_name, t, false), source, 0)
                          : sm.construct(sema::Types::unqualified(t), {source}, 0, 0, sema::Construction::direct, destination);
    }
    sm.pop_scope();
    if (!result.ok() || sm.has_error_since(before)) return failure(before);
    if (kind == move_constructor && nonthrowing) {
      const auto literal = sm.as<ast::Literal>(sm.unary_noexcept(result, 0, 0, /*result_destroyed=*/false));
      nonthrowing = literal && w_->values.rec(literal->value).bits;
    }
    // The constructor potentially invokes the subobject's destructor ([class.base.init]).
    if (!assignment && !sm.check_destructor_access(t, 0, Diag::object_unusable_destructor, base)) return deleted;
    if (assignment) {
      const auto assigned = sm.as<ast::Assign>(result);
      const auto call = sm.as<ast::AssignmentCall>(result);
      return (assigned && assigned->op == ast::AssignOp::trivial_class_copy) || (call && trivial_member(call->function))
                 ? trivial : nontrivial;
    }
    if (const auto call = sm.as<ast::CtorCall>(result); call && trivial_member(call->ctor)) return trivial;
    if (initialization) return sm.as<ast::DefaultInit>(result) ? trivial : nontrivial;
    const auto conversion = sm.as<ast::ImplicitConversion>(result);
    return conversion && conversion->conversion == ast::ConversionKind::lvalue_to_rvalue ? trivial : nontrivial;
  };

  // [class.copy.ctor]/11, [class.copy.assign]/9: never trivial with a virtual function or base.
  auto state = rec.polymorphic || std::ranges::any_of(rec.bases, &sema::BaseRec::virtual_) ? nontrivial : trivial;
  for (const sema::BaseRec& base : rec.bases) state = std::max(state, inspect(types.class_type(base.cls), true, false));
  const auto initialized = [](const sema::FieldRec& f) { return f.dmi || f.init != ConstId::none; };
  if (rec.union_) {
    // A variant member with a nontrivial operation deletes it. A default constructor ignores the
    // others' when one has a default member initializer, and const members unless all are.
    if (initialization && std::ranges::any_of(rec.fields, initialized)) return {std::max(state, nontrivial)};
    bool all_const = !rec.fields.empty();
    for (const sema::FieldRec& f : rec.fields) {
      const QualType element = types.canonical(types.innermost_array_element(f.type));
      all_const &= sema::Types::is_const(element);
      if (initialization && !types.is_class(element) && !types.is_reference(element)) continue;
      const auto s = inspect(f.type, false, f.mutable_);
      state = std::max(state, s == nontrivial ? deleted : s);
    }
    return {initialization && all_const ? deleted : state};
  }
  for (const sema::FieldRec& f : rec.fields) {
    if (!initialization || !initialized(f)) {
      state = std::max(state, inspect(f.type, false, f.mutable_));
      continue;
    }
    state = std::max(state, nontrivial);
    if (types.is_class(types.innermost_array_element(f.type)) &&
        !sm.check_destructor_access(f.type, 0, Diag::object_unusable_destructor)) state = deleted;
  }
  return {state, calls, nonthrowing};
}

// Whether a trivial defaulted member of `rec` declared as `decl` is called for its exception
// specification ([expr.unary.noexcept]): the written one may be potentially-throwing, or an
// operation its definition `calls` is.
bool Program::calls_trivial_member(const sema::ClassRec& rec, const ast::DeclSema& decl, bool calls) const {
  if (rec.union_) return false;
  return decl.has_written_noexcept ? !w_->types.rec(decl.type).fn_noexcept : calls;
}

// Each constructor of the completed class `cls` defaulted on its first declaration
// ([dcl.fct.def.default]), and the implicit copy constructor of a class with a subobject that has
// a defaulted copy constructor.
void Program::defaulted_constructors(u32 item, EntityId cls, sema::ClassRec& rec, bool implicit_copy,
                                     std::optional<u32> point) {
  using enum sema::CopyState;
  using enum SpecialMember;
  auto& types = w_->types;
  const QualType ct = types.class_type(cls);
  const bool dependent = types.is_dependent(ct);
  for (sema::MemberDeclRec& m : rec.members) {
    // An ineligible one is no candidate and is never defined ([special]/6).
    if (m.defaulted == ordinary || m.ineligible) continue;
    const auto function = types.rec(m.type);
    const bool initialization = function.params.empty();
    if (initialization) rec.defaulted_default_ctor = m.entity;
    if (dependent) {  // each specialization decides
      m.defaulted = nontrivial;
      continue;
    }
    const u32 member_item = index(member_decls_.at(std::to_underlying(m.entity)).item);
    SpecialMember kind = default_constructor;
    bool const_source = false;
    bool mismatch = false;  // [dcl.fct.def.default]: not the implicit constructor's type
    if (!initialization) {
      const QualType parameter = function.params.front();
      const QualType source = types.canonical(types.referee(parameter));
      kind = types.rec(parameter).rvalue_ref ? move_constructor : copy_constructor;
      const_source = sema::Types::is_const(source);
      mismatch = sema::Types::is_volatile(source) ||
                 (const_source && (kind == move_constructor || !copy_takes_const(rec, false)));
    }
    const Classified found = mismatch ? Classified{deleted}
                                      : classify_special_member(item, cls, rec, m.entity, kind, const_source, point);
    m.defaulted = found.state;
    m.is_deleted = m.defaulted == deleted;
    auto decl = member_declaration(m.entity);
    m.trivial_call = m.defaulted == trivial && decl && calls_trivial_member(rec, *decl, found.calls);
    if (initialization) rec.trivial_defaulted_default_ctor = m.defaulted == trivial;
    else if (kind == copy_constructor && rec.defaulted_copy != nontrivial) rec.defaulted_copy = m.defaulted;
    if (!decl || (m.defaulted != nontrivial && !m.trivial_call)) continue;
    decl->flags |= sema::decl_flag::definition | sema::decl_flag::inline_;
    defaulted_constructors_.insert_or_assign(m.entity, DefaultedConstructor{{member_item, *decl, kind}});
  }
  if (!implicit_copy || dependent) return;
  // [class.copy.ctor]/7: `C(C&)` when a subobject's copy takes a non-const reference.
  if (!rec.closure) rec.defaulted_copy_const = copy_takes_const(rec, false);
  const auto depends_on_defaulting = [&](QualType t) {
    return classes_.defaulted_copy_of(t) != ordinary || volatile_class(t);
  };
  if (std::ranges::none_of(rec.bases, [&](const sema::BaseRec& b) { return depends_on_defaulting(types.class_type(b.cls)); }) &&
      std::ranges::none_of(rec.fields, [&](const sema::FieldRec& f) { return depends_on_defaulting(f.type); })) return;
  if (rec.closure) {  // its captures were copied where it is defined
    rec.defaulted_copy = trivial;
    for (const sema::FieldRec& f : rec.fields) {
      if (types.is_reference(f.type)) continue;
      const auto [captured_nontrivial, captured_deleted] = classes_.copy_of(f.type);
      rec.defaulted_copy = std::max(rec.defaulted_copy, captured_deleted ? deleted : captured_nontrivial ? nontrivial : trivial);
    }
  } else {
    rec.defaulted_copy =
        classify_special_member(item, cls, rec, EntityId::none, copy_constructor, rec.defaulted_copy_const, point).state;
  }
  rec.copy_deleted = rec.defaulted_copy == deleted;
}

// The definition of a defaulted constructor, analysed on first use.
const Result<ast::BodySema>& Program::defaulted_constructor_body(DefaultedConstructor& constructor) {
  if (constructor.body) return *constructor.body;
  const Synthesized& s = constructor.definition;
  const EntityId cls = w_->entities.rec(s.decl.entity).scope;
  if (s.kind == SpecialMember::default_constructor || s.kind == SpecialMember::inheriting_constructor) {
    std::optional<Instantiation> instantiation;
    if (const auto args = class_args_.find(std::to_underlying(cls)); args != class_args_.end())
      instantiation = Instantiation{s.decl, args->second};
    auto body = BodyAnalysis(*this, s.item, std::move(instantiation)).implicit_default_constructor(s.decl);
    return constructor.body.emplace(std::move(body));
  }
  Result<ast::BodySema> out;
  ast::Builder b(w_->ins, &arena_);
  const auto q = synthesis_questions(cls, s.item);
  sema::Sema sm(*w_, b, *q, out.diags, id(s.item), 0);
  sm.current_class = cls;
  sm.current_function = s.decl.entity;
  sm.in_function_body = true;
  sm.this_type = this_type(s.decl);
  const Ex root = copy_constructor_root(sm, cls, s.decl, s.kind == SpecialMember::move_constructor);
  const std::vector<ast::LocalRec> locals(sm.locals().begin(), sm.locals().end());
  out.value = b.commit(ast::BodySema{root.ok() ? root.id : NodeId::none, b.seq(std::span<const ast::LocalRec>(locals)),
                                     b.seq(std::span<const ast::ExpansionRec>{}), b.seq(std::span<const u32>{}), QualType{}, 0,
                                     b.seq(std::span<const ast::ClosureDef>{})});
  out.demands = std::move(sm.demands);
  return constructor.body.emplace(std::move(out));
}

// [except.spec]: the implicit exception specification of a special member defaulted on its first
// declaration without a noexcept-specifier, or of an implicit copy assignment operator. It is
// non-throwing unless an expression of the definition is potentially-throwing.
std::optional<bool> Program::defaulted_nonthrowing(EntityId f) {
  const auto constructor = defaulted_constructors_.find(f);
  const auto assignment = copy_assignments_.find(f);
  if (constructor == defaulted_constructors_.end() && assignment == copy_assignments_.end()) return std::nullopt;
  const Synthesized& s = constructor != defaulted_constructors_.end() ? constructor->second.definition
                                                                      : assignment->second.definition;
  if (s.decl.has_written_noexcept) return std::nullopt;
  const auto [slot, fresh] = defaulted_nonthrowing_.try_emplace(f, std::nullopt);
  if (!fresh) return slot->second.value_or(false);
  NodeId root = NodeId::none;
  if (constructor != defaulted_constructors_.end()) {
    root = defaulted_constructor_body(constructor->second).value.tree;
  } else {
    require_copy_assignment(f);
    if (assignment->second.body) root = assignment->second.body->tree;
  }
  bool nonthrowing = false;
  if (root != NodeId::none) {
    ast::Builder b(w_->ins, &arena_);
    std::vector<engine::Diagnostic> diags;
    const EntityId cls = w_->entities.rec(f).scope;
    const auto q = synthesis_questions(cls, s.item);
    sema::Sema sm(*w_, b, *q, diags, id(s.item), 0);
    sm.current_class = cls;
    sm.current_function = f;
    const Ex definition{b.adopt(root), 0, 0};
    const auto literal = sm.as<ast::Literal>(sm.unary_noexcept(definition, 0, 0, /*result_destroyed=*/false));
    nonthrowing = literal && w_->values.rec(literal->value).bits && diags.empty();
  }
  defaulted_nonthrowing_[f] = nonthrowing;
  return nonthrowing;
}

std::optional<QualType> Program::copy_move_constructor_parameter(const sema::MemberDeclRec& member, QualType owner) const {
  if (!member.is_ctor || member.is_template) return std::nullopt;
  const auto& types = w_->types;
  const sema::TypeRec function = types.rec(member.type);
  if (function.params.empty()) return std::nullopt;
  const QualType parameter = function.params.front();
  if (!types.is_reference(parameter) ||
      types.canonical(sema::Types::unqualified(types.referee(parameter))) != types.canonical(owner)) return std::nullopt;

  // [class.copy.ctor]/1–3: parameters after the first must have default arguments.
  std::size_t required = function.params.size();
  if (auto deferred = member_default_tokens_.find(member.entity); deferred != member_default_tokens_.end()) {
    while (required > 1 && deferred->second[required - 1]) --required;
  } else {
    while (required > 1 && required - 1 < member.defaults.size() && member.defaults[required - 1] != NodeId::none) --required;
  }
  return required == 1 ? std::optional(parameter) : std::nullopt;
}

std::optional<QualType> Program::assignment_parameter(const sema::MemberDeclRec& member, QualType owner) const {
  if (!member.is_function || member.is_static || member.is_template ||
      w_->ins.names.spelling(member.name) != "operator=")
    return std::nullopt;
  const auto& types = w_->types;
  const sema::TypeRec function = types.rec(member.type);
  if (function.params.size() != 1 || function.variadic) return std::nullopt;
  const QualType parameter = function.params.front();
  const QualType type = types.is_reference(parameter) ? types.referee(parameter) : parameter;
  if (sema::Types::unqualified(types.canonical(type)) != owner) return std::nullopt;
  return parameter;
}

void Program::eligible_special_members(u32 item, EntityId cls, sema::ClassRec& rec, u32 point) {
  if (std::ranges::all_of(rec.members, [](const sema::MemberDeclRec& m) { return m.constraints == ConstId::none; })) return;
  auto& types = w_->types;
  const QualType ct = types.class_type(cls);
  if (types.is_dependent(ct)) return;
  enum class Kind : u8 { none, default_constructor, copy_constructor, move_constructor, copy_assignment, move_assignment, destructor };
  const auto kind_of = [&](const sema::MemberDeclRec& m) {
    if (!m.is_function || m.is_template || m.is_static) return Kind::none;
    if (m.is_dtor) return Kind::destructor;
    if (m.is_ctor) {
      if (const auto p = copy_move_constructor_parameter(m, ct))
        return types.rec(*p).rvalue_ref ? Kind::move_constructor : Kind::copy_constructor;
      // [class.default.ctor]/1: callable with no arguments.
      const bool defaults = !m.defaults.empty() && m.defaults.front() != NodeId::none;
      return types.rec(m.type).params.empty() || defaults ? Kind::default_constructor : Kind::none;
    }
    if (const auto p = assignment_parameter(m, ct)) return types.rec(*p).rvalue_ref ? Kind::move_assignment : Kind::copy_assignment;
    return Kind::none;
  };
  std::vector<Kind> kinds;
  for (const sema::MemberDeclRec& m : rec.members) kinds.push_back(kind_of(m));
  // Satisfied in the specialization, its arguments substituted when its members were declared.
  std::vector<bool> satisfied(rec.members.size(), true);
  bool hard_error = false;  // already reported where the constraint is
  for (std::size_t i = 0; i < rec.members.size(); ++i) {
    const sema::MemberDeclRec& m = rec.members[i];
    if (m.constraints == ConstId::none || kinds[i] == Kind::none) continue;
    satisfied[i] = this->satisfied(m.constraints, point).value_or(true);
    hard_error |= satisfaction_failed(m.constraints);
  }
  // Not eligible: unsatisfied, or another of its kind and parameters with satisfied constraints is
  // more constrained ([temp.constr.order]).
  sema::Templates t = templates();
  for (std::size_t i = 0; i < rec.members.size(); ++i) {
    sema::MemberDeclRec& m = rec.members[i];
    const Kind kind = kinds[i];
    if (kind == Kind::none) continue;
    if (!satisfied[i]) {
      m.ineligible = true;
      continue;
    }
    for (std::size_t j = 0; j < rec.members.size() && !m.ineligible; ++j) {
      const sema::MemberDeclRec& o = rec.members[j];
      if (j == i || !satisfied[j] || kinds[j] != kind || (m.constraints == ConstId::none && o.constraints == ConstId::none))
        continue;
      const auto a = types.rec(types.canonical(m.type));
      const auto b = types.rec(types.canonical(o.type));
      if (a.params != b.params || a.variadic != b.variadic || a.fn_cv != b.fn_cv || a.fn_ref != b.fn_ref) continue;
      const auto comparable = [&](ConstId c) {
        if (c == ConstId::none || !w_->ins.values.is<ast::VBoundConstraint>(c)) return c;
        return bound_form(c, point, false).value_or(
            w_->ins.intern_value(ast::VConstraint{1, w_->ins.intern_seq(std::span<const ConstId>{})}));
      };
      const ConstId mc = comparable(m.constraints);
      const ConstId oc = comparable(o.constraints);
      m.ineligible = t.subsumes(oc, mc) && !t.subsumes(mc, oc);
    }
  }
  // [class.dtor]/4: overload resolution among the prospective destructors selects one.
  std::size_t declared = 0, eligible = 0;
  for (const sema::MemberDeclRec& m : rec.members)
    if (m.is_dtor) {
      ++declared;
      if (!m.ineligible) ++eligible;
    }
  if (declared == 0 || eligible == 1 || hard_error) return;
  // Reported at the first prospective destructor's declaration.
  engine::Loc at{std::to_underlying(id(item)), 0};
  for (const sema::MemberDeclRec& m : rec.members)
    if (const auto decl = m.is_dtor ? member_decl(m.entity) : std::nullopt) {
      at = {std::to_underlying(decl->item), 0};
      break;
    }
  end_diags_.push_back({at, sema::diag_id(eligible == 0 ? Diag::destructor_unselected : Diag::destructor_ambiguous),
                        {engine::DiagArg{std::to_underlying(ct), w_->types.fp(ct)}}});
}

bool Program::special_members(u32 item, EntityId cls, sema::ClassRec& rec, std::vector<engine::Diagnostic>* class_diags,
                              sema::Sema* closure_context, std::optional<u32> point) {
  sema::Types& types = w_->types;
  QualType ct = types.class_type(cls);
  bool user_copy = false;
  bool user_move = false;
  bool user_copy_assignment = false;
  bool user_move_assignment = false;
  const sema::MemberDeclRec* user_dtor = nullptr;
  // [class.virtual]: polymorphic through any base, with a virtual destructor through any base.
  rec.polymorphic = false;
  bool overrides_destructor = false;
  for (const sema::BaseRec& edge : rec.bases)
    if (const sema::ClassRec* base = classes_.find(edge.cls)) {
      rec.polymorphic |= base->polymorphic;
      overrides_destructor |= base->virtual_destructor;
    }
  rec.virtual_destructor = overrides_destructor;
  for (const sema::MemberDeclRec& m : rec.members) {
    if (const auto parameter = assignment_parameter(m, ct)) {
      if (types.rec(*parameter).rvalue_ref) user_move_assignment = true;
      else user_copy_assignment = true;
    }
    if (m.is_virtual) rec.polymorphic = true;
    // The selected destructor, of the prospective ones ([class.dtor]/4).
    if (m.is_dtor && (!user_dtor || (user_dtor->ineligible && !m.ineligible))) {
      user_dtor = &m;
      rec.declared_destructor = m.entity;
      rec.virtual_destructor |= m.is_virtual;
    }
    if (!m.is_ctor) continue;
    rec.user_ctors = true;
    if (const auto parameter = copy_move_constructor_parameter(m, ct)) {
      (types.rec(*parameter).rvalue_ref ? user_move : user_copy) = true;
    }
  }
  ast::Builder b(w_->ins, &arena_);
  auto synthesize = [&](bool copy) {
    std::string cname(w_->ins.names.spelling(w_->entities.rec(cls).name));
    QualType void_ = types.builtin(sema::Builtin::void_);
    std::vector<QualType> ps;
    std::vector<ast::ParamSema> params;
    if (copy) {
      ps.push_back(types.lvalue_ref(rec.defaulted_copy_const ? types.add_cv(ct, sema::Cv::const_) : ct));
      params.push_back({EntityId::none, ps[0], w_->ins.names.intern("other"), NodeId::none, 0});
    }
    const bool virtual_destructor = !copy && rec.virtual_destructor;
    QualType type = types.function(void_, ps, false, LangLinkage::cxx, sema::Cv::none, ast::RefQual::none,
                                   virtual_destructor && rec.destructor_noexcept.value_or(false));
    ast::DeclSema d{};
    d.is_virtual = virtual_destructor;
    d.kind = ast::DeclKind::function;
    d.type = type;
    d.linkage = ast::Linkage::external;
    d.storage = ast::Storage::none;
    d.access = ast::Access::public_;
    d.flags = sema::decl_flag::member | sema::decl_flag::implicit | sema::decl_flag::definition | sema::decl_flag::inline_ |
              (copy ? sema::decl_flag::constructor : sema::decl_flag::destructor);
    d.attributes = b.seq(std::span<const NodeId>{});
    d.constraint = NodeId::none;
    d.constraints = ast::ConstId::none;
    d.contracts = NodeId::none;
    d.params = b.seq(std::span<const ast::ParamSema>(params));
    d.template_params = b.seq(std::span<const ast::TemplateParamSema>{});
    d.entity = w_->entities.entity({copy ? sema::EntityKind::constructor : sema::EntityKind::destructor,
                                    w_->ins.names.intern(copy ? cname : "~" + cname), type, LangLinkage::cxx,
                                    ast::Linkage::external, {}, cls});
    if (copy) {
      defaulted_constructors_.insert_or_assign(
          d.entity, DefaultedConstructor{{item, b.commit(d), SpecialMember::copy_constructor}});
      return d.entity;
    }
    synth_.push_back({item, b.commit(d), SpecialMember::destructor});
    return synth_.back().decl.entity;
  };
  // The types of its subobjects: its direct bases', then its members' ([class.base.init]/13).
  std::vector<QualType> subobjects;
  for (const sema::BaseRec& b : rec.bases) subobjects.push_back(types.class_type(b.cls));
  for (const sema::FieldRec& f : rec.fields) subobjects.push_back(f.type);
  // A virtual base is reached through the vptr ([class.mi], Itanium C++ ABI §2.5.2).
  rec.layout_requires_virtual_support = rec.polymorphic || std::ranges::any_of(rec.bases, &sema::BaseRec::virtual_) ||
                                        std::ranges::any_of(subobjects, [&](QualType t) {
                                          return classes_.layout_requires_virtual_support(t);
                                        });
  // Only a class definition or an instantiation can admit the class or its subobjects
  // (`complete_virtual_members`, after this); closures keep the virtual layout guard.
  rec.virtual_layout_unsupported = rec.layout_requires_virtual_support;
  const auto declaration = user_dtor ? destructor_declarations_.find(user_dtor->entity) : destructor_declarations_.end();
  const bool defaulted_destructor = !rec.virtual_destructor && declaration != destructor_declarations_.end() &&
                                    declaration->second.defaulted;
  const bool manual_union_destruction = rec.union_ && user_dtor && !defaulted_destructor;
  // An unnamed union cannot declare a destructor: one with a nontrivially destructible variant
  // member has a deleted destructor ([class.dtor]/7 before P3074, as GCC and Clang implement).
  // The class that holds an anonymous one destroys that member in its own destructor (#2135).
  const bool unnamed_union = rec.union_ && w_->ins.names.spelling(w_->entities.rec(cls).name).empty();
  if (class_diags && rec.union_ && !user_dtor && !unnamed_union && std::ranges::any_of(subobjects, [&](QualType t) {
        return classes_.destructor_of(t) != EntityId::none;
      })) {
    // The implicit destructor of a nontrivial-member union has separate C++26 rules (#203).
    class_diags->push_back({{std::to_underlying(id(item)), 0}, sema::diag_id(Diag::not_supported),
                           {engine::diag_arg(std::to_underlying(lex::Tk::kw_union))}});
  }
  // [except.spec]: the absence of an explicit destructor specification takes the
  // specification of the destructor that would be implicitly declared.
  std::optional<bool> implicit_noexcept = true;
  bool dependent_destructor = false;
  rec.destructor_usable = !user_dtor || !user_dtor->is_deleted;
  const bool nontrivial_subobject_destructor = std::ranges::any_of(subobjects, [&](QualType t) {
    return classes_.destructor_of(t) != EntityId::none;
  });
  // [class.dtor]/7: a variant member with a nontrivial destructor deletes the defaulted one.
  if (rec.union_ && (defaulted_destructor || (unnamed_union && !user_dtor)) && nontrivial_subobject_destructor)
    rec.destructor_usable = false;
  for (std::size_t i = 0; i < subobjects.size(); ++i) {
    const QualType element = types.innermost_array_element(subobjects[i]);
    const sema::TypeRec type = types.rec(element);
    if ((type.kind != sema::TypeKind::class_ || rec.closure) &&
        type.kind != sema::TypeKind::pointer && type.kind != sema::TypeKind::reference &&
        type.kind != sema::TypeKind::member_pointer && types.is_dependent(rec.closure ? element : subobjects[i])) {
      if (implicit_noexcept != false) implicit_noexcept.reset();
      if (rec.closure) dependent_destructor = true;
      else if (!manual_union_destruction) rec.destructor_usable = false;
      continue;
    }
    if (type.kind != sema::TypeKind::class_) continue;
    const auto* record = classes_.find(type.entity);
    // A user-provided destructor does not destroy an anonymous union's variant members
    // ([class.dtor]/13), so their destructors are not potentially invoked (#2135).
    if (record && record->union_ && i >= rec.bases.size() && user_dtor && !defaulted_destructor &&
        w_->ins.names.spelling(rec.fields[i - rec.bases.size()].name).empty())
      continue;
    if (record && record->destructor_noexcept == false) implicit_noexcept = false;
    else if ((!record || !record->destructor_noexcept) && implicit_noexcept != false) implicit_noexcept.reset();
    if (manual_union_destruction) continue;  // no implicit variant destructor calls
    if (rec.closure && record && record->destructor_dependent) {
      dependent_destructor = true;
      continue;
    }
    if (!record || !record->destructor_usable) {
      rec.destructor_usable = false;
      continue;
    }
    const EntityId destructor = record->destructor_declaration();
    if (destructor == EntityId::none) continue;
    const auto access = record->access_of(destructor);
    // [class.access.general]: the closure has its enclosing context's access. A capture of
    // this class type does not meet [class.protected]'s derived-object rule.
    const bool accessible = access == ast::Access::public_ ||
                            (i < rec.bases.size() && access == ast::Access::protected_) ||
                            record->befriends(cls, w_->entities) ||
                            (user_dtor && record->befriends(user_dtor->entity, w_->entities)) ||
                            (closure_context && closure_context->class_rec(type.entity) &&
                             closure_context->accessible(type.entity, ast::Access::private_));
    rec.destructor_usable &= accessible;
  }
  // A concrete capture can make destruction unusable even with other captures still dependent.
  rec.destructor_dependent = dependent_destructor && rec.destructor_usable;
  rec.destructor_usable &= !dependent_destructor;
  // [class.mem.general]: the parenthesized specification is evaluated in the complete class.
  const bool deferred_dtor_exception = user_dtor && special_member_exception_tokens_.contains(user_dtor->entity);
  if (!deferred_dtor_exception)
    rec.destructor_noexcept = declaration != destructor_declarations_.end() && declaration->second.nonthrowing
                                ? declaration->second.nonthrowing : implicit_noexcept;
  if (declaration != destructor_declarations_.end()) declaration->second.implicit_nonthrowing = implicit_noexcept;
  // A subobject's specification is still deferred to an enclosing class: recompute it then.
  if (!deferred_dtor_exception && !rec.destructor_noexcept && !rec.closure && !types.is_dependent(ct))
    pending_implicit_destructors_.insert(cls);
  else
    pending_implicit_destructors_.erase(cls);
  pending_virtual_destructor_checks_.erase(cls);
  if (class_diags && !types.is_dependent(ct) &&
      !check_virtual_destructor(item, cls, rec, deferred_dtor_exception, *class_diags, true))
    pending_virtual_destructor_checks_[cls] = {item, deferred_dtor_exception};
  // [class.default.ctor]/2: a variant without a default member initializer does not delete the
  // named union's default constructor in spec mode. GCC and Clang use the earlier rule (#2135).
  // Anonymous union constructors still use that rule until their enclosing-class handling is
  // supported (#203).
  if (!rec.user_ctors && !rec.closure && !types.is_dependent(ct)) {
    const bool spec_named_union = rec.union_ && !unnamed_union && compatibility() == ast::Compatibility::spec;
    const auto initialized = [](const sema::FieldRec& f) { return f.dmi || f.init != ConstId::none; };
    const auto nontrivial_default = [&](this auto&& self, QualType t) -> bool {
      t = types.innermost_array_element(t);
      if (!types.is_class(t)) return false;
      const auto* r = classes_.find(types.class_of(t));
      if (!r || r->default_deleted || r->polymorphic) return true;
      if (r->user_ctors) return !r->trivial_defaulted_default_ctor;
      return std::ranges::any_of(r->bases, [&](const sema::BaseRec& b) { return b.virtual_ || self(types.class_type(b.cls)); }) ||
             std::ranges::any_of(r->fields, [&](const sema::FieldRec& f) { return initialized(f) || self(f.type); });
    };
    const bool deleted = rec.union_ ? !spec_named_union && std::ranges::none_of(rec.fields, initialized) &&
                                          std::ranges::any_of(rec.fields, [&](const sema::FieldRec& f) { return nontrivial_default(f.type); })
                                    : std::ranges::any_of(rec.fields, [&](const sema::FieldRec& f) {
                                        const QualType element = types.innermost_array_element(f.type);
                                        const auto* r = types.is_class(element) ? classes_.find(types.class_of(element)) : nullptr;
                                        return !initialized(f) && r && r->default_deleted;
                                      });
    if (deleted) rec.default_deleted = true;
  }
  // [class.copy.ctor]/6: either user-declared move operation deletes the otherwise implicit copy.
  const bool deletes_implicit_copy = user_move || user_move_assignment;
  const bool implicit_copy = !user_copy && !deletes_implicit_copy;
  defaulted_constructors(item, cls, rec, implicit_copy, point);
  // [class.prop]: of the declared copy and move constructors that are not deleted, one is not trivial.
  bool copy_usable = false;
  for (const sema::MemberDeclRec& m : rec.members) {
    const auto parameter = m.is_ctor && !m.is_deleted && !m.ineligible ? copy_move_constructor_parameter(m, ct) : std::nullopt;
    if (!parameter) continue;
    const bool nontrivial = m.defaulted != sema::CopyState::trivial;
    if (types.rec(*parameter).rvalue_ref) {
      rec.move_usable = true;
      rec.move_nontrivial |= nontrivial;
    } else {
      copy_usable = true;
      if (nontrivial) rec.copy_ctor = m.entity;
    }
  }
  if (user_copy) rec.copy_deleted = !copy_usable;
  // [class.dtor]: a destructor defaulted on its first declaration is trivial when every subobject's
  // is, and needs no cleanup. Otherwise it and the implicit destructor destroy the subobjects.
  if (user_dtor && !defaulted_destructor) {
    rec.destructor = user_dtor->entity;
  } else if (!rec.union_ && nontrivial_subobject_destructor && !user_dtor) {
    rec.destructor = synthesize(false);
  } else if (!rec.union_ && nontrivial_subobject_destructor && !types.is_dependent(ct)) {
    rec.destructor = user_dtor->entity;
    if (auto d = member_declaration(user_dtor->entity); d && rec.destructor_usable) {
      d->flags |= sema::decl_flag::definition | sema::decl_flag::inline_;
      if (!d->has_written_noexcept && implicit_noexcept == false) {
        const auto f = types.rec(d->type);
        d->type = types.function(f.inner, f.params, f.variadic, f.linkage, f.fn_cv, f.fn_ref, false);
        special_member_exception_types_[user_dtor->entity] = d->type;
      }
      defaulted_destructors_.emplace(d->entity, Synthesized{item, *d, SpecialMember::destructor});
    }
  }
  // [class.copy.ctor]/10–11: the implicit copy constructor is deleted with a member's, and not
  // trivial when a member's is not.
  if (!user_copy && deletes_implicit_copy) rec.copy_deleted = true;
  // GCC's call rule asks whether a class subobject deletes it, however its copy is classified.
  if (implicit_copy)
    for (QualType t : subobjects)
      if (!types.is_reference(t)) rec.copy_deleted_by_class_subobject |= classes_.copy_of(t).second;
  // A volatile class member deletes the implicit copy ([class.copy.ctor]/10), and so does a
  // subobject whose copy it deletes; GCC copies such a member as if it were not volatile. Its
  // rule then needs every other subobject's copy trivial and usable (volatile-member-call-abi).
  if (implicit_copy && rec.copy_deleted && !rec.closure && !rec.union_ && !types.is_dependent(ct)) {
    bool volatile_cause = false, other_cause = false;
    for (QualType t : subobjects) {
      if (types.is_reference(t)) {
        other_cause |= types.rec(t).rvalue_ref;
        continue;
      }
      const QualType element = types.canonical(types.innermost_array_element(t));
      const sema::ClassRec* sub = types.is_class(element) ? classes_.find(types.class_of(element)) : nullptr;
      const auto [nontrivial, deleted] = classes_.copy_of(t);
      if (nontrivial || (deleted && !(sub && sub->copy_deleted_by_volatile_subobject))) other_cause = true;
      else volatile_cause |= volatile_class(t) || deleted;
    }
    rec.copy_deleted_by_volatile_subobject = volatile_cause && !other_cause;
  }
  if (implicit_copy && rec.defaulted_copy == sema::CopyState::ordinary) {
    bool nontrivial = false;
    for (QualType t : subobjects) {
      if (types.is_reference(t)) {
        rec.copy_deleted |= types.rec(t).rvalue_ref;
        continue;
      }
      auto [n, del] = classes_.copy_of(t);
      rec.copy_deleted = rec.copy_deleted || del;
      nontrivial = nontrivial || n;
    }
    // [class.copy.ctor]/10: a variant member's nontrivial copy constructor deletes the union's (#2146).
    if (rec.union_ && nontrivial) rec.copy_deleted = true;
    if (!rec.copy_deleted && nontrivial && !rec.layout_requires_virtual_support) rec.copy_ctor = synthesize(true);
  } else if (implicit_copy && rec.defaulted_copy == sema::CopyState::nontrivial && !rec.layout_requires_virtual_support) {
    rec.copy_ctor = synthesize(true);
  }
  // [class.copy.ctor]/8, 10–11: implicit move requires no user-declared copy, move or destructor.
  const bool implicit_move = implicit_copy && !user_copy_assignment && !user_dtor;
  const auto volatile_field = [&](const sema::FieldRec& f) { return volatile_class(f.type); };
  const bool volatile_classes = !rec.closure && !types.is_dependent(ct) && std::ranges::any_of(rec.fields, volatile_field);
  // Overload resolution decides about a subobject with a defaulted move, which can be inaccessible
  // or not take a const member.
  const bool defaulted_moves = !rec.closure && !types.is_dependent(ct) && std::ranges::any_of(subobjects, [&](QualType t) {
    t = types.canonical(types.innermost_array_element(t));
    const auto* sub = types.is_class(t) ? classes_.find(types.class_of(t)) : nullptr;
    const auto* move = sub ? classes_.declared_move(types.class_of(t), *sub) : nullptr;
    return move && move->defaulted != sema::CopyState::ordinary;
  });
  if (implicit_move && (volatile_classes || defaulted_moves)) {
    const auto move = classify_special_member(item, cls, rec, EntityId::none, SpecialMember::move_constructor, false, point).state;
    rec.move_usable = move != sema::CopyState::deleted;
    rec.move_nontrivial = rec.move_usable && move != sema::CopyState::trivial;
  } else if (implicit_move) {
    rec.move_usable = !rec.copy_deleted || std::ranges::none_of(subobjects, [&](QualType t) {
                        return !types.is_reference(t) && classes_.unmovable(t);
                      });
    rec.move_nontrivial = rec.polymorphic || std::ranges::any_of(subobjects, [&](QualType t) {
      return !types.is_reference(t) && classes_.move_nontrivial(t);
    });
    // [class.copy.ctor]/10: and a variant member's nontrivial move deletes the union's (#2146).
    if (rec.union_ && rec.move_nontrivial) rec.move_usable = rec.move_nontrivial = false;
  }
  // A subobject's constructor template selected for the move makes it usable and nontrivial
  // (`class_trivial_copyability`); ycxx does not define it yet (#244, #2079).
  if (implicit_move && rec.move_template_nontrivial) rec.move_usable = rec.move_nontrivial = true;
  // [class.copy.ctor]/8, /14: where it would not do what the copy does, the implicit move constructor
  // is a member of its own, defined as a defaulted one is (#244).
  if (implicit_move && rec.move_usable && !rec.union_ && !rec.closure && !types.is_dependent(ct) &&
      !rec.layout_requires_virtual_support && classes_.moves_subobject(rec))
    declare_move_constructor(item, cls, rec, point);
  // Itanium C++ ABI §1.1, §2.4: these properties decide whether a derived class can reuse padding.
  auto pod_type = [&](QualType t) {
    while (types.is_array(t)) t = types.rec(t).inner;
    if (types.is_reference(t)) return false;
    const sema::ClassRec* m = types.is_class(t) ? classes_.find(types.class_of(t)) : nullptr;
    return !m || m->pod;
  };
  // [dcl.fct.def.default]/5: defaulting a special member on a later declaration is user-provided.
  const auto first_defaulted = [&](const sema::MemberDeclRec& member) {
    if (member.defaulted != sema::CopyState::ordinary || member.explicit_defaulted_assignment) return true;
    const auto decl = member_decl(member.entity);
    const auto first = decl ? decl_sema(*decl) : std::nullopt;
    return first && defaulted_member_definition(index(decl->item), *first);
  };
  const bool cxx11_pod = compatibility_ == ast::Compatibility::clang &&
                         (w_->target.operating_system == ast::OperatingSystem::darwin || w_->target.is_wasm());
  // [class.default.ctor]/1: a constructor callable with zero arguments (not a template).
  const auto is_default_ctor = [&](const sema::MemberDeclRec& m) {
    if (!m.is_ctor || m.is_template) return false;
    if (types.rec(m.type).params.empty()) return true;
    if (auto deferred = member_default_tokens_.find(m.entity); deferred != member_default_tokens_.end())
      return !deferred->second.empty() && deferred->second.front();
    return !m.defaults.empty() && m.defaults.front() != NodeId::none;
  };
  const auto counts_as_user_provided = [&](const sema::MemberDeclRec& member) {
    // An ineligible assignment does not count ([special]/6), as Clang and GCC lay classes out.
    if (member.is_deleted || first_defaulted(member)) return false;
    if (member.is_dtor || (!member.ineligible && assignment_parameter(member, ct))) return true;
    if (!member.is_ctor) return false;
    if (!cxx11_pod) return true;  // C++03: any user-declared ctor disqualifies POD
    // C++11 [class]/6: only user-provided default, copy, or move constructors disqualify triviality.
    return !member.ineligible && (is_default_ctor(member) || copy_move_constructor_parameter(member, ct).has_value());
  };
  const bool user_provided_member = std::ranges::any_of(rec.members, counts_as_user_provided);
  rec.pod = !rec.layout_requires_virtual_support && !user_provided_member &&
            std::ranges::none_of(rec.fields, &sema::FieldRec::dmi) &&
            std::ranges::all_of(rec.fields, [&](const sema::FieldRec& f) { return pod_type(f.type); });
  if (cxx11_pod) {
    // Darwin and WebAssembly Clang use the C++11 POD-for-layout rule: a trivial/deleted default
    // constructor, uniform access control, at most one class in the hierarchy with NSDMs, and
    // the first NSDM (unwrapping arrays) not matching any direct base class.
    const bool default_constructor = !rec.user_ctors || std::ranges::any_of(rec.members, [&](const sema::MemberDeclRec& m) {
      return is_default_ctor(m) && !m.ineligible && (m.is_deleted || first_defaulted(m));
    });
    const bool one_access = std::ranges::adjacent_find(rec.fields, [&](const sema::FieldRec& a, const sema::FieldRec& b) {
      return rec.access_of(a.entity) != rec.access_of(b.entity);
    }) == rec.fields.end();
    const auto has_data_members = [&](this const auto& self, EntityId c) -> bool {
      const auto* r = classes_.find(c);
      if (!r) return false;
      if (!r->fields.empty()) return true;
      return std::ranges::any_of(r->bases, [&](const sema::BaseRec& b) { return self(b.cls); });
    };
    std::size_t bases_with_fields = 0;
    bool bases_ok = true;
    for (const sema::BaseRec& b : rec.bases) {
      const auto* base = classes_.find(b.cls);
      if (!base) continue;
      if (!base->pod) {
        bases_ok = false;
        break;
      }
      if (has_data_members(b.cls)) ++bases_with_fields;
    }
    bases_ok = bases_ok && (rec.fields.empty() ? bases_with_fields <= 1 : bases_with_fields == 0);
    bool first_member_ok = true;
    if (!rec.fields.empty()) {
      const QualType first = types.innermost_array_element(rec.fields.front().type);
      if (types.is_class(first)) {
        const EntityId first_cls = types.class_of(first);
        first_member_ok = std::ranges::none_of(rec.bases, [&](const sema::BaseRec& b) { return b.cls == first_cls; });
      }
    }
    // No operation of a volatile class member is trivial for it, even one that is deleted.
    rec.pod = rec.pod && default_constructor && one_access && std::ranges::none_of(rec.fields, volatile_field) &&
              bases_ok && first_member_ok;
  } else {
    // The Itanium rule uses the C++03 aggregate layout. Section 2.4 finalization reserves
    // the full size of an otherwise POD record even with potentially overlapping fields.
    rec.pod = rec.pod && rec.bases.empty() && std::ranges::all_of(rec.fields, [&](const sema::FieldRec& f) {
      return rec.access_of(f.entity) == ast::Access::public_ &&
             (compatibility_ != ast::Compatibility::gcc || !f.no_unique_address);
    });
  }
  defaulted_assignments(item, cls, rec, point);
  if (!user_copy_assignment) declare_copy_assignment(item, cls, rec, deletes_implicit_copy, implicit_move, point);
  return implicit_move;
}

// The implicit move constructor of `cls`, `C(C&&)`, when it moves a subobject differently from
// the copy ([class.copy.ctor]/8, /10, /14). Overload resolution selects each subobject's
// constructor. One defined as deleted is not declared ([over.match.funcs.general]/8), so an
// rvalue selects the copy.
void Program::declare_move_constructor(u32 item, EntityId cls, sema::ClassRec& rec, std::optional<u32> point) {
  using enum sema::CopyState;
  const auto found = classify_special_member(item, cls, rec, EntityId::none, SpecialMember::move_constructor, false, point);
  if (found.state == deleted) {
    rec.move_usable = rec.move_nontrivial = false;
    return;
  }
  // `unsupported`: the copy still stands in, and `Sema::construct` reports what it cannot move.
  if (found.state != nontrivial && found.state != trivial) return;
  auto& types = w_->types;
  const QualType parameter = types.rvalue_ref(types.class_type(cls));
  const auto& owner = w_->entities.rec(cls);
  ast::Builder b(w_->ins, &arena_);
  ast::DeclSema decl{};
  decl.kind = ast::DeclKind::function;
  // Its implicit exception specification is part of its type ([except.spec]/8).
  decl.type = types.function(types.builtin(sema::Builtin::void_), std::span(&parameter, 1), false, LangLinkage::cxx,
                             sema::Cv::none, ast::RefQual::none, found.nonthrowing);
  decl.linkage = ast::Linkage::external;
  decl.storage = ast::Storage::none;
  decl.access = ast::Access::public_;
  decl.flags = sema::decl_flag::member | sema::decl_flag::implicit | sema::decl_flag::definition |
               sema::decl_flag::inline_ | sema::decl_flag::constructor;
  decl.attributes = b.seq(std::span<const NodeId>{});
  decl.annotations = b.seq(std::span<const ast::AnnotationSema>{});
  decl.constraint = NodeId::none;
  decl.constraints = ast::ConstId::none;
  decl.contracts = NodeId::none;
  const ast::ParamSema param{EntityId::none, parameter, w_->ins.names.intern("other"), NodeId::none, 0};
  decl.params = b.seq(std::span(&param, 1));
  decl.template_params = b.seq(std::span<const ast::TemplateParamSema>{});
  decl.entity = w_->entities.entity({sema::EntityKind::constructor, owner.name, decl.type, LangLinkage::cxx,
                                     ast::Linkage::external, {}, cls});
  sema::MemberDeclRec member{};
  member.name = owner.name;
  member.type = decl.type;
  member.entity = decl.entity;
  member.is_function = true;
  member.is_ctor = true;
  // A trivial one transfers the representation, as one defaulted on its first declaration does
  // (`defaulted_constructors`); it is called only for its exception specification.
  member.defaulted = found.state;
  member.trivial_call = found.state == trivial && calls_trivial_member(rec, decl, found.calls);
  rec.move_usable = true;
  rec.move_nontrivial |= found.state == nontrivial;
  if (found.state == nontrivial || member.trivial_call)
    defaulted_constructors_.insert_or_assign(decl.entity,
                                             DefaultedConstructor{{item, b.commit(decl), SpecialMember::move_constructor}});
  rec.members.push_back(std::move(member));
}

void Program::prepare_move_constructor(u32 item, EntityId cls, sema::ClassRec& rec) {
  const auto& owner = w_->entities.rec(cls);
  if (classes_.declared_move(cls, rec)) return;  // `declare_move_constructor`
  if (!rec.copy_deleted || !rec.move_usable || !rec.move_nontrivial || rec.union_ ||
      rec.layout_requires_virtual_support || rec.unapplied_layout || !rec.bases.empty() ||
      owner.templ != EntityId::none || !is_namespace(outermost_class_scope(cls)) || items_->items[item].template_depth)
    return;
  // [class.copy.ctor]: a deleted or inaccessible subobject destructor deletes the move.
  if (!rec.destructor_usable) return;

  auto& types = w_->types;
  const QualType type = types.class_type(cls);
  const QualType parameter = types.rvalue_ref(type);
  const NameId other = w_->ins.names.intern("other");
  ast::Builder b(w_->ins, &arena_);
  std::vector<engine::Diagnostic> diags;
  AtItem q(*this, item, false);
  q.completing_class = cls;
  sema::Sema sm(*w_, b, q, diags, id(item), 0);
  sm.current_class = cls;
  sm.this_type = types.pointer(type);
  sm.push_scope();
  sm.declare_local(other, parameter, sema::local_flag::parameter, 0, false);
  const Ex source = sm.static_cast_to(sm.name_expr(other, 0, 0), parameter, 0);

  std::vector<ast::Child> statements;
  for (u32 i = 0; i < rec.fields.size(); ++i) {
    const auto& field = rec.fields[i];
    const bool class_field = types.is_class(field.type);
    if (!class_field && !types.is_scalar(field.type)) return;
    // [class.copy.ctor]: direct-initialize each field from the corresponding source xvalue.
    Ex member = sm.member(source, false, field.name, 0, 0, 0);
    Ex init = class_field ? sm.construct(field.type, {member}, 0, 0) : sm.convert(member, field.type, 0);
    if (!init.ok()) return;
    if (class_field) {
      const auto nonthrowing = sm.as<ast::Literal>(sm.unary_noexcept(init, 0, 0));
      if (!nonthrowing || !w_->values.rec(nonthrowing->value).bits) return;
    }
    statements.push_back({sm.node(ast::MemberInit{i, field.type, {init.id, 0}}, 0, 0).id, 0});
  }
  if (sm.has_error_since(0)) return;

  statements.push_back({sm.node(ast::Compound{b.list({})}, 0, 0).id, 0});
  const Ex root = sm.node(ast::Compound{b.list(statements)}, 0, 0);
  sm.pop_scope();
  const std::vector<ast::LocalRec> locals(sm.locals().begin(), sm.locals().end());
  const ast::BodySema body = b.commit(ast::BodySema{
      root.id, b.seq(std::span<const ast::LocalRec>(locals)), b.seq(std::span<const ast::ExpansionRec>{}),
      b.seq(std::span<const ast::u32>{}), QualType{}, 0, b.seq(std::span<const ast::ClosureDef>{})});

  ast::DeclSema decl{};
  decl.kind = ast::DeclKind::function;
  decl.type = types.function(types.builtin(sema::Builtin::void_), std::span(&parameter, 1), false,
                             LangLinkage::cxx, sema::Cv::none, ast::RefQual::none, true);
  decl.linkage = ast::Linkage::external;
  decl.storage = ast::Storage::none;
  decl.access = ast::Access::public_;
  decl.flags = sema::decl_flag::member | sema::decl_flag::implicit | sema::decl_flag::definition |
               sema::decl_flag::inline_ | sema::decl_flag::constructor;
  decl.attributes = b.seq(std::span<const NodeId>{});
  decl.annotations = b.seq(std::span<const ast::AnnotationSema>{});
  decl.constraint = NodeId::none;
  decl.constraints = ast::ConstId::none;
  decl.contracts = NodeId::none;
  const ast::ParamSema param{EntityId::none, parameter, other, NodeId::none, 0};
  decl.params = b.seq(std::span(&param, 1));
  decl.template_params = b.seq(std::span<const ast::TemplateParamSema>{});
  decl.entity = w_->entities.entity({sema::EntityKind::constructor, owner.name, decl.type, LangLinkage::cxx,
                                     ast::Linkage::external, {}, cls});
  sema::MemberDeclRec member{};
  member.name = owner.name;
  member.type = decl.type;
  member.entity = decl.entity;
  member.is_function = true;
  member.is_ctor = true;
  rec.members.push_back(std::move(member));
  move_constructors_.try_emplace(decl.entity, PendingMoveConstructor{
      {item, b.commit(decl), SpecialMember::move_constructor}, body, std::move(sm.demands)});
}

// Each assignment operator of the completed class `cls` defaulted on its first declaration
// ([dcl.fct.def.default], [class.copy.assign]).
void Program::defaulted_assignments(u32 item, EntityId cls, sema::ClassRec& rec, std::optional<u32> point) {
  using sema::CopyAssignment;
  using enum SpecialMember;
  auto& types = w_->types;
  const QualType ct = types.class_type(cls);
  if (types.is_dependent(ct)) return;
  for (sema::MemberDeclRec& m : rec.members) {
    const auto parameter = m.explicit_defaulted_assignment && !m.ineligible ? assignment_parameter(m, ct) : std::nullopt;
    if (!parameter) continue;
    const auto function = types.rec(m.type);
    const QualType source = types.canonical(types.referee(*parameter));
    const auto kind = types.rec(*parameter).rvalue_ref ? move_assignment : copy_assignment;
    const bool const_source = sema::Types::is_const(source);
    const u32 member_item = index(member_decls_.at(std::to_underlying(m.entity)).item);
    // Not the implicit operator's type ([dcl.fct.def.default]).
    const bool mismatch = sema::Types::is_volatile(source) || function.fn_cv != sema::Cv::none ||
                          (const_source && (kind == move_assignment || !copy_takes_const(rec, true)));
    const bool const_member = std::ranges::any_of(rec.fields, [&](const sema::FieldRec& f) {
      const QualType t = types.canonical(types.innermost_array_element(f.type));
      return !types.is_class(t) && !types.is_reference(t) && sema::Types::is_const(t);
    });
    const Classified found = mismatch ? Classified{sema::CopyState::deleted}
                                      : classify_special_member(item, cls, rec, m.entity, kind, const_source, point);
    switch (found.state) {
    case sema::CopyState::trivial: m.copy_assignment = CopyAssignment::trivial; break;
    case sema::CopyState::nontrivial: m.copy_assignment = CopyAssignment::memberwise; break;
    case sema::CopyState::deleted: m.copy_assignment = const_member ? CopyAssignment::const_member : CopyAssignment::deleted; break;
    case sema::CopyState::ordinary:
    case sema::CopyState::unsupported: m.copy_assignment = CopyAssignment::unsupported; break;
    }
    auto d = member_declaration(m.entity);
    if (!d || (m.copy_assignment != CopyAssignment::trivial && m.copy_assignment != CopyAssignment::memberwise)) continue;
    ast::ParamSema param{EntityId::none, *parameter, w_->ins.names.intern("other"), NodeId::none, 0};
    d->params = w_->ins.intern_seq(std::span<const ast::ParamSema>(&param, 1));
    d->flags |= sema::decl_flag::definition | sema::decl_flag::inline_;
    m.trivial_call = m.copy_assignment == CopyAssignment::trivial && calls_trivial_member(rec, *d, found.calls);
    PendingCopyAssignment pending{{member_item, *d, kind}, m.copy_assignment};
    pending.calls = found.calls && !rec.union_;
    copy_assignments_.insert_or_assign(m.entity, std::move(pending));
  }
}

void Program::declare_copy_assignment(u32 item, EntityId cls, sema::ClassRec& rec, bool user_move, bool implicit_move,
                                      std::optional<u32> point) {
  using sema::CopyAssignment;
  auto& types = w_->types;
  const QualType ct = types.class_type(cls);
  if (types.is_dependent(ct)) return;
  const NameId name = w_->ins.names.intern("operator=");

  bool const_parameter = true;
  bool trivial = !rec.layout_requires_virtual_support;
  bool memberwise = !rec.layout_requires_virtual_support && rec.bases.empty() && !rec.union_ && !rec.closure &&
                    w_->entities.rec(cls).templ == EntityId::none && items_->items[item].template_depth == 0;
  bool deleted = rec.closure && rec.default_deleted;
  bool const_member = false;
  bool move_differs = false;  // a subobject's move assignment may not be its trivial copy
  const auto inspect = [&](QualType t, bool base) {
    if (types.is_reference(t)) {
      deleted = true;
      return;
    }
    if (types.is_array(t)) memberwise = false;
    while (types.is_array(t)) t = types.add_cv(types.rec(t).inner, sema::Types::cv(t));
    t = types.canonical(t);
    if (!types.is_class(t)) {
      const_member |= sema::Types::is_const(t);
      trivial &= types.is_object(t) && !types.is_member_pointer(t);
      memberwise &= types.is_object(t) && !types.is_member_pointer(t);
      return;
    }
    const auto* sub = classes_.find(types.class_of(t));
    if (!sub) {
      trivial = false;
      memberwise = false;
      return;
    }
    const QualType owner = sema::Types::unqualified(t);
    const_parameter &= std::ranges::any_of(sub->members, [&](const sema::MemberDeclRec& m) {
      const auto p = assignment_parameter(m, owner);
      return p && !types.rec(*p).rvalue_ref &&
             (!types.is_reference(*p) || sema::Types::is_const(types.canonical(types.referee(*p))));
    });
    const auto* copy = sub->implicit_copy_assignment();
    const bool sole = copy && std::ranges::count(sub->members, name, &sema::MemberDeclRec::name) == 1;
    trivial &= sole && copy->copy_assignment == CopyAssignment::trivial && !sema::Types::is_const(t);
    move_differs |= !(sole && copy->copy_assignment == CopyAssignment::trivial);
    // [class.copy.assign]/7: a variant member's nontrivial assignment deletes the union's (#2146).
    if (rec.union_ && !base && !(sole && copy->copy_assignment == CopyAssignment::trivial)) deleted = true;
    // Preserve a proved deleted base copy. Other nontrivial base operations are deferred.
    if (base && sole) {
      const_member |= copy->copy_assignment == CopyAssignment::const_member;
      deleted |= copy->copy_assignment == CopyAssignment::deleted;
    }
  };
  for (const auto& b : rec.bases) inspect(types.class_type(b.cls), true);
  for (const auto& f : rec.fields) inspect(f.type, false);

  bool calls = false;  // a trivial operator calls a trivial member of a subobject's class
  const auto record_body = [&](u32 definition_item, ast::DeclSema d, QualType source, CopyAssignment state,
                                SpecialMember kind, bool calls_member) {
    if (state != CopyAssignment::trivial && state != CopyAssignment::memberwise) return;
    ast::ParamSema param{EntityId::none, source, w_->ins.names.intern("other"), NodeId::none, 0};
    d.params = w_->ins.intern_seq(std::span<const ast::ParamSema>(&param, 1));
    PendingCopyAssignment pending{{definition_item, d, kind}, state};
    pending.calls = calls_member;
    copy_assignments_.try_emplace(d.entity, std::move(pending));
  };
  // [class.copy.assign]/7: an operator of a volatile class member is selected like any other.
  if (!rec.closure && std::ranges::any_of(rec.fields, [&](const sema::FieldRec& f) { return volatile_class(f.type); })) {
    const auto found = classify_special_member(item, cls, rec, EntityId::none, SpecialMember::copy_assignment,
                                               const_parameter, point).state;
    deleted |= found == sema::CopyState::deleted;
    trivial &= found == sema::CopyState::trivial;
    memberwise &= found == sema::CopyState::trivial || found == sema::CopyState::nontrivial;
  }
  CopyAssignment state = const_member ? CopyAssignment::const_member
                         : deleted || user_move ? CopyAssignment::deleted
                         : trivial ? CopyAssignment::trivial
                         : memberwise ? CopyAssignment::memberwise : CopyAssignment::unsupported;
  // [class.copy.assign]/9, /10, /12: otherwise overload resolution selects each base's and
  // member's assignment, an array's element by element; a failed one deletes the operator, and
  // it is trivial when each selected one is (a member's defaulted operator among them). A class
  // with virtual functions or bases is classified too; its layout is checked at the first use.
  if ((state == CopyAssignment::unsupported || state == CopyAssignment::memberwise) && !rec.closure) {
    const auto found = classify_special_member(item, cls, rec, EntityId::none, SpecialMember::copy_assignment,
                                               const_parameter, point);
    calls = found.calls && !rec.union_;
    switch (found.state) {
    case sema::CopyState::trivial: state = CopyAssignment::trivial; break;
    case sema::CopyState::nontrivial: state = CopyAssignment::memberwise; break;
    case sema::CopyState::deleted: state = CopyAssignment::deleted; break;
    case sema::CopyState::ordinary:
    case sema::CopyState::unsupported: break;
    }
  }
  // The implicit operator `C& operator=(source)`, of `state`, defined on first use when it can be.
  const auto declare = [&](QualType source, CopyAssignment state, SpecialMember kind, bool calls_member) {
    const QualType result = types.lvalue_ref(ct);
    const QualType type = types.function(result, std::span<const QualType>(&source, 1), false, LangLinkage::cxx);
    const EntityId entity = w_->entities.entity({sema::EntityKind::function, name, type, LangLinkage::cxx,
                                                  ast::Linkage::external, {}, cls});
    sema::MemberDeclRec candidate{};
    candidate.name = name;
    candidate.entity = entity;
    candidate.type = type;
    candidate.is_function = true;
    candidate.copy_assignment = state;
    candidate.trivial_call = state == CopyAssignment::trivial && calls_member;
    rec.members.push_back(std::move(candidate));
    if (state != CopyAssignment::trivial && state != CopyAssignment::memberwise) return;

    ast::DeclSema d = invalid_decl();
    d.kind = ast::DeclKind::function;
    d.entity = entity;
    d.type = type;
    d.linkage = ast::Linkage::external;
    d.storage = ast::Storage::none;
    d.access = ast::Access::public_;
    d.flags = sema::decl_flag::member | sema::decl_flag::implicit | sema::decl_flag::definition |
              sema::decl_flag::inline_ | sema::decl_flag::constexpr_;
    d.attributes = w_->ins.intern_seq(std::span<const NodeId>{});
    d.template_params = w_->ins.intern_seq(std::span<const ast::TemplateParamSema>{});
    record_body(item, d, source, state, kind, calls_member);
  };
  declare(types.lvalue_ref(const_parameter ? types.add_cv(ct, sema::Cv::const_) : ct), state,
          SpecialMember::copy_assignment, calls);

  // [class.copy.assign]/4: the implicit move assignment `C& operator=(C&&)`. It is declared here
  // only where it can differ from the copy, which an rvalue otherwise selects to the same effect.
  // Defined as deleted, it is no candidate ([over.match.funcs.general]/8).
  if (!implicit_move || rec.closure || state == CopyAssignment::const_member ||
      (state == CopyAssignment::trivial && !move_differs))
    return;
  const auto moved = classify_special_member(item, cls, rec, EntityId::none, SpecialMember::move_assignment, false, point);
  CopyAssignment move = CopyAssignment::unsupported;
  switch (moved.state) {
  case sema::CopyState::trivial: move = CopyAssignment::trivial; break;
  case sema::CopyState::nontrivial: move = CopyAssignment::memberwise; break;
  case sema::CopyState::deleted: return;
  case sema::CopyState::ordinary:
  case sema::CopyState::unsupported: break;
  }
  // Both a representation copy: the copy serves.
  if (move == CopyAssignment::trivial && state == CopyAssignment::trivial && !moved.calls && !calls) return;
  declare(types.rvalue_ref(ct), move, SpecialMember::move_assignment, moved.calls && !rec.union_);
}

sema::CopyAssignment Program::require_copy_assignment(EntityId f) {
  using sema::CopyAssignment;
  auto it = copy_assignments_.find(f);
  if (it == copy_assignments_.end() || it->second.checking) return CopyAssignment::unsupported;
  auto& copy = it->second;
  if (copy.body || (copy.state != CopyAssignment::trivial && copy.state != CopyAssignment::memberwise)) return copy.state;
  const Synthesized& s = copy.definition;
  const EntityId cls = w_->entities.rec(f).scope;
  // A class whose virtual layout ycxx cannot give (#309, #310) has no subobjects to assign.
  if (classes_.rec(cls).virtual_layout_unsupported) return copy.state = CopyAssignment::unsupported;
  copy.checking = true;
  ast::Builder b(w_->ins, &arena_);
  std::vector<engine::Diagnostic> diags;
  const auto q = synthesis_questions(cls, s.item);
  sema::Sema sm(*w_, b, *q, diags, id(s.item), 0);
  sm.current_class = cls;
  sm.current_function = f;
  sm.this_type = this_type(s.decl);
  const auto param = w_->ins.seqs.at(s.decl.params, 0);
  sm.push_scope();
  sm.declare_local(param.name, param.type, sema::local_flag::parameter, 0, false);
  const bool move = s.kind == SpecialMember::move_assignment;
  Ex source = sm.name_expr(param.name, 0, 0);
  if (move) source = sm.static_cast_to(source, param.type, 0);
  const Ex root = copy_assignment_body(sm, cls, source, copy.state == CopyAssignment::trivial && !copy.calls, move);
  copy.checking = false;
  if (!root.ok() || !diags.empty()) {
    const bool unsupported = diags.empty() || std::ranges::any_of(diags, [](const engine::Diagnostic& d) {
      return d.id == sema::diag_id(Diag::unsupported_copy_assignment) || d.id == sema::diag_id(Diag::not_supported);
    });
    copy.state = unsupported ? CopyAssignment::unsupported : CopyAssignment::deleted;
    return copy.state;
  }
  copy.body = b.commit(ast::BodySema{root.id, b.seq(sm.locals()), b.seq(std::span<const ast::ExpansionRec>{}),
                                    b.seq(std::span<const u32>{}), QualType{}, 0,
                                    b.seq(std::span<const ast::ClosureDef>{})});
  copy.demands = std::move(sm.demands);
  sm.pop_scope();
  return copy.state;
}

// [class.copy.assign]/12: the body of a defaulted copy or move assignment from `source`, the
// whole object's representation at once when `representation_copy`.
// A class name that denotes both a direct nonvirtual base and a virtual base of `rec`.
bool Program::repeated_base(const sema::ClassRec& rec, EntityId base) {
  return rec.vbase_layout && std::ranges::contains(rec.vbase_layout->virtual_bases, base) &&
         std::ranges::any_of(rec.bases, [&](const sema::BaseRec& b) { return !b.virtual_ && b.cls == base; });
}

Ex Program::direct_base(sema::Sema& sm, EntityId cls, Ex e, u32 index) {
  const sema::ClassRec& rec = classes_.rec(cls);
  const EntityId base = rec.bases[index].cls;
  if (!e.ok() || !repeated_base(rec, base)) return sm.to_base(e, base, 0);
  // The conversion to a direct base names the direct nonvirtual one: irgen and the interpreter
  // look among the direct bases first.
  const QualType bt = w_->types.add_cv(w_->types.class_type(base), sema::Types::cv(e.type()));
  const ast::ExprInfo info{bt, e.cat(), 0};
  return sm.node(ast::ImplicitConversion{info, ast::ConversionKind::derived_to_base, base, sema::Sema::at(e, e.begin)},
                 e.begin, e.end, info);
}

Ex Program::virtual_base(sema::Sema& sm, EntityId cls, Ex e, EntityId base) {
  const sema::ClassRec& rec = classes_.rec(cls);
  if (!e.ok() || !repeated_base(rec, base)) return sm.to_base(e, base, 0);
  // Through the first direct base that reaches it as a virtual base.
  for (const sema::BaseRec& b : rec.bases) {
    if (b.virtual_ && b.cls == base) return sm.to_base(e, base, 0);
    const auto* r = classes_.find(b.cls);
    if (r && r->vbase_layout && std::ranges::contains(r->vbase_layout->virtual_bases, base))
      return sm.to_base(sm.to_base(e, b.cls, 0), base, 0);
  }
  return sm.to_base(e, base, 0);
}

Ex Program::copy_assignment_body(sema::Sema& sm, EntityId cls, Ex source, bool representation_copy, bool move) {
  const Ex self = sm.this_expr(0, 0);
  const Ex destination = sm.unary(ast::UnaryOp::deref, self, 0, 0, 0);
  if (!destination.ok() || !source.ok()) return {};
  std::vector<ast::Child> statements;
  const auto append = [&](Ex expr) {
    if (!expr.ok()) return false;
    if (w_->types.is_class(expr.type()) && !expr.glvalue())
      expr = sm.materialize(expr, sema::Types::unqualified(expr.type()), false);
    statements.push_back({sm.node(ast::ExprStmt{{expr.id, 0}}, 0, 0).id, 0});
    return true;
  };

  if (representation_copy) {
    const auto info = destination.info;
    if (!append(sm.node(ast::Assign{info, ast::AssignOp::trivial_class_copy,
                                    {destination.id, 0}, {source.id, 0}, info.type}, 0, 0, info))) return {};
  } else {
    // [class.copy.assign]/12: the direct bases, then the members; an array element by element, or
    // as a whole when its elements' assignment is trivial.
    const auto element_of = [&](Ex array, sema::u64 i, bool xvalue, QualType t) {
      const QualType index = w_->types.builtin(sema::Builtin::int_);
      const Ex at = sm.literal(index, w_->values.integer(index, i), ast::ValueCategory::prvalue, 0, 0);
      const Ex element = sm.subscript(array, at, 0, 0);
      return xvalue ? sm.static_cast_to(element, w_->types.rvalue_ref(element.ok() ? element.type() : t), 0) : element;
    };
    const auto assign = [&](this const auto& self_, Ex to, Ex from, QualType t) -> bool {
      if (!w_->types.is_array(t)) return append(sm.assign(sema::Sema::AsgOp::assign, to, from, 0));
      Ex first = to, source_first = from;
      QualType element = w_->types.canonical(t);
      while (w_->types.is_array(element)) {
        element = w_->types.canonical(w_->types.rec(element).inner);
        first = element_of(first, 0, false, element);
        source_first = element_of(source_first, 0, move, element);
      }
      const Ex probe = sm.assign(sema::Sema::AsgOp::assign, first, source_first, 0);
      if (!probe.ok()) return false;
      const auto assigned = sm.as<ast::Assign>(probe);
      if (!w_->types.is_class(element) || (assigned && assigned->op == ast::AssignOp::trivial_class_copy)) {
        const ast::ExprInfo info{t, ast::ValueCategory::lvalue, 0};
        return append(sm.node(ast::Assign{info, ast::AssignOp::trivial_class_copy, {to.id, 0}, {from.id, 0}, t}, 0, 0, info));
      }
      const sema::TypeRec array = w_->types.rec(w_->types.canonical(t));
      for (sema::u64 i = 0; i < array.bound; ++i)
        if (!self_(element_of(to, i, false, array.inner), element_of(from, i, move, array.inner), array.inner)) return false;
      return true;
    };
    const auto& record = classes_.rec(cls);
    if (!(std::ranges::all_of(std::views::iota(u32{0}, u32(record.bases.size())), [&](u32 i) {
      return assign(direct_base(sm, cls, destination, i), direct_base(sm, cls, source, i), w_->types.class_type(record.bases[i].cls));
    }) && std::ranges::all_of(record.fields, [&](const sema::FieldRec& field) {
      return assign(sm.member(self, true, field.name, 0, 0, 0), sm.member(source, false, field.name, 0, 0, 0), field.type);
    }))) return {};
  }
  statements.push_back({sm.node(ast::Return{{destination.id, 0}}, 0, 0).id, 0});
  return sm.node(ast::Compound{sm.builder().list(statements)}, 0, 0);
}

// The copy of the object `src` designates as an initializer of type `t` ([class.copy.ctor]/14):
// a class through its copy constructor; an array whose elements' copy is not trivial element by
// element, else as a whole.
// [class.compare.default]: the expanded list of subobjects of `x` and `y`, objects of class `cls`
// (the direct bases in declaration order, then the non-static data members, an array's elements
// in increasing index order), given pairwise to `each` until it returns false. False when the
// class has a reference or variant member, which makes a defaulted comparison deleted.
bool Program::comparison_subobjects(sema::Sema& sm, EntityId cls, Ex x, Ex y, std::function_ref<bool(Ex, Ex)> each) {
  const sema::ClassRec& rec = classes_.rec(cls);
  if (rec.union_) return false;
  bool more = true;
  auto pair = [&](this const auto& self, Ex a, Ex b, QualType t) -> void {
    if (!more) return;
    if (w_->types.is_array(t)) {
      const sema::TypeRec r = w_->types.rec(t);
      const QualType index = w_->types.builtin(sema::Builtin::int_);
      for (sema::u64 i = 0; more && i < r.bound; ++i) {
        auto at = [&] { return sm.literal(index, w_->values.integer(index, i), ast::ValueCategory::prvalue, 0, 0); };
        self(sm.subscript(a, at(), 0, 0), sm.subscript(b, at(), 0, 0), r.inner);
      }
      return;
    }
    more = each(a, b);
  };
  for (const sema::FieldRec& f : rec.fields)
    if (w_->types.is_reference(f.type) || (w_->ins.names.spelling(f.name).empty() && !f.bit_width))
      return false;  // an anonymous union's variant members
  for (const sema::BaseRec& base : rec.bases)
    pair(sm.to_base(x, base.cls, 0), sm.to_base(y, base.cls, 0), w_->types.class_type(base.cls));
  for (const sema::FieldRec& f : rec.fields)
    if (!w_->ins.names.spelling(f.name).empty())  // an unnamed bit-field is not a member ([class.bit])
      pair(sm.member(x, false, f.name, 0, 0, 0), sm.member(y, false, f.name, 0, 0, 0), f.type);
  return true;
}

// [class.eq]: `x == y` for the defaulted equality operator of class `cls`. The subobjects are
// compared pairwise, each `xi == yi` contextually converted to `bool`, joined by `&&` so the first
// `false` decides; `true` with no subobjects. Nullopt when the operator is deleted
// ([class.compare.default]: a reference or variant member); a comparison that is not usable
// leaves its diagnostics in `sm` ([class.eq]).
std::optional<Ex> Program::defaulted_equality(sema::Sema& sm, EntityId cls, Ex x, Ex y) {
  using BinOp = sema::Sema::BinOp;
  std::optional<Ex> all;
  bool ok = true;
  if (!comparison_subobjects(sm, cls, x, y, [&](Ex a, Ex b) {
        Ex c = sm.to_bool(sm.binary(BinOp::eq, a, b, 0), 0);
        if (c.ok()) all = all ? sm.binary(BinOp::logical_and, *all, c, 0) : c;
        ok = c.ok() && all->ok();
        return ok;
      }) || !ok)
    return std::nullopt;
  return all ? *all : sm.bool_literal(true, 0, 0);
}

// [class.spaceship]: with a declared return type of `auto`, R is the common comparison category
// of the subobjects' `xi <=> yi` (/2), `std::strong_ordering` with none; the operator is deleted
// when one is not a comparison category type. Each result is converted to R (/1). Nullopt when
// deleted or not usable, with diagnostics for a comparison that fails analysis.
// (Synthesizing a comparison from `==` and `<` when `<=>` has no viable candidate is #1197.)
std::optional<Program::DefaultedThreeWay> Program::defaulted_three_way(sema::Sema& sm, EntityId cls, Ex x, Ex y,
                                                                       QualType declared) {
  using Ordering = sema::Sema::Ordering;
  std::vector<Ex> compared;
  bool ok = true;
  if (!comparison_subobjects(sm, cls, x, y, [&](Ex a, Ex b) {
        const Ex c = sm.binary(sema::Sema::BinOp::spaceship, a, b, 0);
        ok = c.ok();
        if (ok) compared.push_back(c);
        return ok;
      }) || !ok)
    return std::nullopt;
  DefaultedThreeWay r{declared, {}, {}};
  if (w_->types.has_placeholder(declared)) {
    Ordering common = Ordering::strong;
    for (const Ex& c : compared) {
      const auto k = sm.ordering_of(c.type());
      if (!k) return std::nullopt;
      common = std::min(common, *k);
    }
    const auto category = sm.comparison_category(common, 0u);
    if (!category) return std::nullopt;
    r.result = category->type;
  }
  const QualType result = w_->types.canonical(sema::Types::unqualified(r.result));
  // The synthesized three-way comparison of type R ([class.spaceship]/1): `static_cast<R>(c)`.
  auto synthesized = [&](Ex c) {
    if (w_->types.canonical(sema::Types::unqualified(c.type())) == result) return sm.convert(c, r.result, 0);
    return sm.static_cast_to(c, r.result, 0, true);
  };
  const QualType int_type = w_->types.builtin(sema::Builtin::int_);
  const bool compare_with_equality = sm.compatibility() == ast::Compatibility::gcc;
  for (const Ex& c : compared) {
    const std::size_t before = sm.diag_count();
    const Ex initializer = synthesized(c);
    if (!initializer.ok()) {
      // [class.spaceship]/1.2, /2.2: a standard category has no conversion to a scalar
      // builtin type. This failure makes the synthesized comparison undefined. Keep errors
      // for unsupported casts, including conversions between comparison categories (#339).
      if (w_->types.builtin_of(result) && sm.ordering_of(c.type()) && sm.diag_count() == before + 1 &&
          sm.diagnostics().back().id == sema::diag_id(Diag::no_conversion))
        sm.diagnostics().resize(before);
      return std::nullopt;
    }
    // [class.spaceship]/3: test `vi != 0` with `vi` naming the initialized local in both
    // completion and the body. GCC uses the negation of the contextual bool value of `vi == 0`.
    const u32 local = sm.declare_local(sm.no_name(), r.result, 0, 0, false);
    const Ex variable = sm.node(ast::LocalVar{local, sema::Sema::at(initializer, 0), sm.destructor_of(r.result)}, 0, 0);
    sm.set_local_decl(local, variable.id);
    sm.set_initialized(local);
    const Ex zero = sm.literal(int_type, w_->values.integer(int_type, 0), ast::ValueCategory::prvalue, 0, 1);
    const auto op = compare_with_equality ? sema::Sema::BinOp::eq : sema::Sema::BinOp::ne;
    Ex unequal = sm.to_bool(sm.binary(op, sm.local_ref(local, 0, 0), zero, 0), 0);
    if (compare_with_equality && unequal.ok()) unequal = sm.unary(ast::UnaryOp::not_, unequal, 0, 0, 0);
    if (!unequal.ok()) return std::nullopt;
    r.subobjects.push_back({initializer, variable, unequal, {}, local});
  }
  // `static_cast<R>(std::strong_ordering::equal)`: for a comparison category R, the value its
  // `equivalent` (or `equal`) member names ([cmp.categories]).
  const auto own = sm.ordering_of(r.result);
  const auto category = sm.comparison_category(own ? *own : Ordering::strong, 0u);
  if (!category) return std::nullopt;
  const EntityId equal = category->values[1];
  r.equal = synthesized(sm.static_member(w_->types.class_of(category->type), equal, w_->entities.rec(equal).type, 0, 0));
  if (!r.equal.ok()) return std::nullopt;
  // [class.spaceship]/3, [except.spec]: initializing the return value can throw. Resolve it
  // after forming the synthesized comparisons, which determine implicit deletion (/2.2).
  for (auto& part : r.subobjects) {
    part.return_value = sm.init_return(sm.local_ref(part.local, 0, 0), r.result);
    if (!part.return_value.ok()) break;
  }
  return r;
}

std::optional<Program::ComparisonOperands> Program::comparison_operands(sema::Sema& sm, const ast::DeclSema& f,
                                                                       std::span<const u32> params) {
  const sema::TypeRec fn = w_->types.rec(f.type);
  auto parameter = [&](std::size_t i) {
    const ast::ExprInfo info{w_->types.referee(fn.params[i]), ast::ValueCategory::lvalue, 0};
    return sm.node(ast::LocalRef{info, params[i]}, 0, 0, info);
  };
  const bool member = f.flags & sema::decl_flag::member;
  if (params.size() != (member ? 1u : 2u)) return std::nullopt;
  const EntityId cls = member ? w_->entities.rec(f.entity).scope : w_->types.class_of(w_->types.referee(fn.params[0]));
  Ex x = member ? sm.unary(ast::UnaryOp::deref, sm.this_expr(0, 0), 0, 0, 0) : parameter(0);
  return ComparisonOperands{cls, x, parameter(member ? 0 : 1)};
}

std::optional<Ex> Program::defaulted_comparison_result(sema::Sema& sm, const ast::DeclSema& f, std::span<const u32> params) {
  const auto operands = comparison_operands(sm, f, params);
  if (!operands) return std::nullopt;
  return defaulted_equality(sm, operands->cls, operands->x, operands->y);
}

// [class.compare.default]: once its class is complete, whether each defaulted comparison operator
// function declared in it (a member or a friend) is deleted, and its implicit exception
// specification ([except.spec]): non-throwing unless an expression of the implicit definition
// is potentially-throwing.
void Program::complete_defaulted_comparisons(EntityId cls, sema::ClassRec& rec, std::optional<u32> point) {
  // The three-way comparison operator functions defined as defaulted, members and friends, each
  // with its declaration: the sources of the implicit `operator==` ([class.compare.default]/5).
  std::vector<std::pair<DeclId, ast::DeclSema>> spaceships;
  // `implicit` is the declaration of an implicit `operator==` whose `decl` is its `<=>`'s.
  auto complete = [&](EntityId f, DeclId decl, sema::MemberDeclRec* member, std::optional<ast::DeclSema> implicit) {
    const u32 item = index(decl.item);
    const std::string_view name = w_->ins.names.spelling(w_->entities.rec(f).name);
    if (!defaulted_body(item) || (name != "operator==" && name != "operator<=>")) return;
    const bool three_way = name == "operator<=>";
    // A class template specialization's members are its own analysis of the pattern's items.
    const auto cell = class_member_cells_.find(std::pair(item, std::to_underlying(cls)));
    const ast::ItemSema& is = cell != class_member_cells_.end() ? cell->second.value : item_sema(item).value;
    if (!implicit && ast::number_of(decl.ord) >= w_->ins.seqs.size(is.decls)) return;
    const ast::DeclSema d = implicit ? *implicit : w_->ins.seqs.at(is.decls, ast::number_of(decl.ord));
    if (d.kind != ast::DeclKind::function || d.entity != f) return;
    if (three_way) spaceships.emplace_back(decl, d);
    ast::Builder b(w_->ins, &arena_);
    std::vector<engine::Diagnostic> diags;
    AtItem q(*this, item, true);
    // A specialization's subobject comparisons are looked up at its point of instantiation.
    if (const auto p = class_points_.find(std::to_underlying(cls)); p != class_points_.end()) {
      q.at_point = p->second;
      q.instantiation_calls_all = true;
    } else if (point) {
      q.at_point = *point;
      q.instantiation_calls_all = true;
    }
    q.completing_class = cls;
    q.own_class_complete = true;
    sema::Sema sm(*w_, b, q, diags, id(item), 0);
    sm.current_class = cls;
    sm.current_function = f;
    sm.this_type = this_type(d);
    sm.in_function_body = true;
    sm.push_scope();
    std::vector<u32> params;
    for (const ast::ParamSema& p : w_->ins.seqs.elements(d.params))
      params.push_back(sm.declare_local(p.name, p.type, sema::local_flag::parameter, 0, false));
    // `==` is one expression; `<=>` initializes, tests and returns subobject comparison results
    // or the equal result ([class.spaceship]).
    std::vector<Ex> results;
    std::optional<QualType> result_type;
    bool invalid_return = false;
    if (three_way) {
      if (const auto operands = comparison_operands(sm, d, params))
        if (const auto parts = defaulted_three_way(sm, operands->cls, operands->x, operands->y, w_->types.rec(d.type).inner)) {
          for (const auto& part : parts->subobjects) {
            results.push_back(part.initializer);
            results.push_back(part.unequal);
            results.push_back(part.return_value);
            invalid_return |= !part.return_value.ok();
          }
          results.push_back(parts->equal);
          result_type = parts->result;
        }
    } else if (const std::optional<Ex> equal = defaulted_comparison_result(sm, d, params)) {
      results.push_back(*equal);
    }
    const bool usable = !results.empty() && std::ranges::all_of(results, [](const Ex& e) { return e.ok(); });
    // An implicit `operator==` has no item to analyse: its definition, `return x == y;` as
    // [class.eq] expands it, is formed here.
    std::optional<ast::BodySema> implicit_body;
    if (implicit && usable && diags.empty()) {
      const Ex ret = sm.node(ast::Return{sema::Sema::at(results.front(), 0)}, 0, 0);
      const Ex root = sm.node(ast::Compound{b.list(std::vector<ast::Child>{sema::Sema::at(ret, 0)})}, 0, 0);
      implicit_body = b.commit(ast::BodySema{root.id, b.seq(sm.locals()), b.seq(std::span<const ast::ExpansionRec>{}),
                                             b.seq(std::span<const u32>{}), QualType{}, 0,
                                             b.seq(std::span<const ast::ClosureDef>{})});
    }
    // Deleted: a reference or variant member (no result and nothing diagnosed), or a subobject
    // comparison that finds no viable, an ambiguous, a deleted or an inaccessible function. Any
    // other diagnostic is ycxx's own limitation: the operator stays declared, and analysing its
    // body reports it. Failure to initialize the return value is diagnosed in the body too.
    const bool deleted = !invalid_return && (diags.empty() ? !usable : std::ranges::all_of(diags, [](const engine::Diagnostic& g) {
      return std::ranges::any_of(std::array{Diag::invalid_operands, Diag::ambiguous_call, Diag::class_deduction_ambiguous,
                                            Diag::deleted_function,
                                            Diag::private_member, Diag::protected_member, Diag::inaccessible_base,
                                            Diag::ambiguous_base, Diag::ambiguous_member},
                                 [&](Diag k) { return g.id == sema::diag_id(k); });
    }));
    QualType type = d.type;
    const sema::TypeRec fn = w_->types.rec(d.type);
    // [class.spaceship]/2: a deduced return type is the common comparison category.
    if (!deleted && diags.empty() && result_type)
      type = w_->types.function(*result_type, fn.params, fn.variadic, fn.linkage, fn.fn_cv, fn.fn_ref, fn.fn_noexcept);
    if (!deleted && diags.empty() && !d.has_written_noexcept) {
      const QualType boolean = w_->types.builtin(sema::Builtin::bool_);
      const bool nonthrowing = std::ranges::all_of(results, [&](const Ex& e) {
        const auto literal = sm.as<ast::Literal>(sm.unary_noexcept(e, 0, 0));
        return literal && literal->value == w_->values.integer(boolean, 1);
      });
      if (diags.empty() && nonthrowing) {
        const sema::TypeRec t = w_->types.rec(type);
        type = w_->types.function(t.inner, t.params, t.variadic, t.linkage, t.fn_cv, t.fn_ref, true);
      }
    }
    sm.pop_scope();
    defaulted_comparisons_.insert_or_assign(
        f, DefaultedComparison{deleted, type, decl,
                               implicit || cell != class_member_cells_.end() ? std::optional(d) : std::nullopt});
    if (member) {
      member->is_deleted = deleted;
      member->type = type;  // the deduced return type and implicit noexcept, for calls
    }
    if (implicit) {
      ast::DeclSema definition = completed_declaration(d);
      // A definition this class cannot form is ycxx's own limitation, reported as a written
      // defaulted comparison's body would report it.
      if (!deleted)
        for (const engine::Diagnostic& g : diags)
          if (!std::ranges::contains(end_diags_, g)) end_diags_.push_back(g);
      implicit_equalities_.insert_or_assign(
          f, ImplicitEquality{{item, definition, SpecialMember::equality}, std::move(implicit_body), std::move(sm.demands)});
    }
  };
  for (sema::MemberDeclRec& m : rec.members)
    if (m.is_function && !m.is_static && !m.is_template)
      if (const auto decl = member_decl(m.entity)) complete(m.entity, *decl, &m, std::nullopt);
  for (const ast::MemberRec& f : rec.adl_friends) complete(f.entity, f.decl, nullptr, std::nullopt);
  declare_implicit_equalities(rec, spaceships, complete);
}

// [class.compare.default]/5: a member-specification that declares no member or friend named
// `operator==` declares one implicitly for each three-way comparison operator function defined
// as defaulted in it: the same function-definition, with the return type `bool` and the name
// `operator==`, in the same class scope and with the same access, a friend if the `<=>` is one.
// It is defined as defaulted even when the `<=>` is deleted.
void Program::declare_implicit_equalities(
    sema::ClassRec& rec, std::span<const std::pair<DeclId, ast::DeclSema>> spaceships,
    std::function_ref<void(EntityId, DeclId, sema::MemberDeclRec*, std::optional<ast::DeclSema>)> complete) {
  if (spaceships.empty()) return;
  const NameId name = w_->ins.names.intern("operator==");
  const auto named = [&](EntityId e) { return w_->entities.rec(e).name == name; };
  if (std::ranges::contains(rec.members, name, &sema::MemberDeclRec::name) ||
      std::ranges::contains(rec.introduced, name, &sema::MemberDeclRec::name) ||
      std::ranges::any_of(rec.friends, named) ||
      std::ranges::any_of(rec.adl_friends, [&](const ast::MemberRec& f) { return named(f.entity); }))
    return;
  auto& types = w_->types;
  for (const auto& [decl, spaceship] : spaceships) {
    const bool member = spaceship.flags & sema::decl_flag::member;
    const auto source = std::ranges::find(rec.members, spaceship.entity, &sema::MemberDeclRec::entity);
    const auto befriended = std::ranges::find(rec.adl_friends, spaceship.entity, &ast::MemberRec::entity);
    if (member ? source == rec.members.end() : befriended == rec.adl_friends.end()) continue;
    const sema::TypeRec fn = types.rec(spaceship.type);
    // The written exception specification is the `<=>`'s; without one it is implicit ([except.spec]).
    const bool written_noexcept = spaceship.has_written_noexcept && fn.fn_noexcept;
    const QualType type = types.function(types.builtin(sema::Builtin::bool_), fn.params, fn.variadic, fn.linkage,
                                         fn.fn_cv, fn.fn_ref, written_noexcept);
    const sema::EntityRec& origin = w_->entities.rec(spaceship.entity);
    sema::EntityRec e{sema::EntityKind::function, name, type, origin.lang, origin.linkage, origin.first, origin.scope};
    e.constraints = origin.constraints;
    ast::DeclSema d = spaceship;
    d.entity = w_->entities.entity(e);
    d.type = type;
    d.has_trailing_return = false;
    d.flags |= sema::decl_flag::implicit | sema::decl_flag::definition;
    d.flags = u16(d.flags & ~sema::decl_flag::deleted);
    if (!member) {
      // A friend, found by argument-dependent lookup ([basic.lookup.argdep]/4).
      const ast::MemberRec befriend{befriended->decl, d.entity, befriended->access};
      rec.friends.push_back(d.entity);
      rec.adl_friends.push_back(befriend);
      complete(d.entity, decl, nullptr, d);
      continue;
    }
    sema::MemberDeclRec equality = *source;
    equality.name = name;
    equality.entity = d.entity;
    equality.type = type;
    equality.is_deleted = false;
    equality.overridden_virtual = EntityId::none;
    const ast::Access access = rec.access_of(spaceship.entity);
    rec.members.push_back(std::move(equality));
    rec.access.emplace_back(d.entity, access);
    complete(d.entity, decl, &rec.members.back(), d);
  }
}

// The initialization of a subobject of type `t` from the corresponding glvalue `src` of the source
// object ([class.copy.ctor]/14): an xvalue for a move.
Ex Program::copy_from(sema::Sema& sm, Ex src, QualType t, bool move) {
  if (w_->types.is_class(t)) return sm.construct(t, {src}, 0, 0);
  if (!w_->types.is_array(t)) return sm.convert(src, t, 0);
  // An array as a whole when the operation its elements select is trivial.
  const QualType element_type = w_->types.canonical(w_->types.innermost_array_element(t));
  bool whole = true;
  if (w_->types.is_class(element_type)) {
    const QualType zero = w_->types.builtin(sema::Builtin::int_);
    Ex first = src;
    for (QualType a = t; w_->types.is_array(a); a = w_->types.canonical(w_->types.rec(a).inner)) {
      first = sm.subscript(first, sm.literal(zero, w_->values.integer(zero, 0), ast::ValueCategory::prvalue, 0, 0), 0, 0);
      if (move && first.ok()) first = sm.static_cast_to(first, w_->types.rvalue_ref(first.type()), 0);
    }
    const Ex probe = sm.construct(sema::Types::unqualified(element_type), {first}, 0, 0);
    if (!probe.ok()) return probe;
    const auto conversion = sm.as<ast::ImplicitConversion>(probe);
    whole = conversion && conversion->conversion == ast::ConversionKind::lvalue_to_rvalue;
  }
  if (whole) return sm.convert_node(src, ast::ConversionKind::lvalue_to_rvalue, sema::Types::unqualified(t));
  sema::TypeRec r = w_->types.rec(t);
  std::vector<Ex> elems;
  QualType index = w_->types.builtin(sema::Builtin::int_);
  for (sema::u64 i = 0; i < r.bound; ++i) {
    Ex at = sm.literal(index, w_->values.integer(index, i), ast::ValueCategory::prvalue, 0, 0);
    Ex element = sm.subscript(src, at, 0, 0);
    if (move) element = sm.static_cast_to(element, w_->types.rvalue_ref(r.inner), 0);
    elems.push_back(copy_from(sm, element, r.inner, move));
  }
  return sm.list_of(t, std::move(elems), 0, 0);
}

// [class.copy.ctor]/14: the definition of a copy or move constructor initializes each direct base
// and each member from the other object's, in declaration order. No root when one cannot be formed.
Ex Program::copy_constructor_root(sema::Sema& sm, EntityId cls, const ast::DeclSema& decl, bool move) {
  const NameId other = w_->ins.names.intern("other");
  const QualType parameter = w_->ins.seqs.at(decl.params, 0).type;
  sm.push_scope();
  sm.declare_local(other, parameter, sema::local_flag::parameter, 0, false);
  const Ex name = sm.name_expr(other, 0, 0);
  const Ex source = move ? sm.static_cast_to(name, parameter, 0) : name;
  const Ex body = sm.node(ast::Compound{sm.builder().list({})}, 0, 0);
  const Ex root = copy_constructor_body(sm, cls, source, body, move);
  sm.pop_scope();
  return root;
}

Ex Program::copy_constructor_body(sema::Sema& sm, EntityId cls, Ex source, Ex body, bool move) {
  const sema::ClassRec& rec = classes_.rec(cls);
  std::vector<ast::Child> stmts;
  bool failed = false;
  // [class.base.init]/13: the virtual bases first, direct or not, then the nonvirtual ones.
  // `index` is a direct nonvirtual base's, or none for a virtual base.
  std::vector<std::pair<EntityId, std::optional<u32>>> order;
  if (rec.vbase_layout)
    for (const EntityId base : rec.vbase_layout->construction_order) order.emplace_back(base, std::nullopt);
  for (u32 i = 0; i < rec.bases.size(); ++i)
    if (!rec.bases[i].virtual_ || !rec.vbase_layout) order.emplace_back(rec.bases[i].cls, i);
  for (const auto& [base, index] : order) {
    const QualType bt = w_->types.class_type(base);
    const Ex from = index ? direct_base(sm, cls, source, *index) : virtual_base(sm, cls, source, base);
    // A dynamic base, abstract or not, is copied by its own copy constructor.
    const auto* record = classes_.find(base);
    const Ex init = record && record->dynamic
                        ? sm.construct(bt, {from}, 0, 0, sema::Construction::direct, sema::ConstructorDestination::polymorphic_base)
                        : copy_from(sm, from, bt, move);
    failed |= !init.ok();
    stmts.push_back({sm.node(ast::MemberInit{~0u, bt, {init.id, 0}, ~0u, u32(!index)}, 0, 0).id, 0});
  }
  for (u32 i = 0; i < rec.fields.size(); ++i) {
    const sema::FieldRec& f = rec.fields[i];
    Ex from = sm.member(source, false, f.name, 0, 0, 0);
    // An rvalue reference member binds to what the other's refers to.
    if (w_->types.is_reference(f.type) && w_->types.rec(w_->types.canonical(f.type)).rvalue_ref)
      from = sm.static_cast_to(from, f.type, 0);
    const Ex init = copy_from(sm, from, f.type, move);
    failed |= !init.ok();
    stmts.push_back({sm.node(ast::MemberInit{i, f.type, {init.id, 0}}, 0, 0).id, 0});
  }
  stmts.push_back({body.id, 0});
  return failed || sm.has_error_since(0) ? Ex{} : sm.node(ast::Compound{sm.builder().list(stmts)}, 0, 0);
}

const ast::BodySema& Program::synthesized_body(std::size_t i) {
  if (auto it = synth_bodies_.find(i); it != synth_bodies_.end()) return it->second;
  const Synthesized& s = synth_[i];
  if (s.kind == SpecialMember::copy_assignment || s.kind == SpecialMember::move_assignment)
    return *copy_assignments_.at(s.decl.entity).body;
  if (s.kind == SpecialMember::default_constructor) {
    std::optional<Instantiation> inst;
    if (const auto args = class_args_.find(std::to_underlying(w_->entities.rec(s.decl.entity).scope)); args != class_args_.end())
      inst = Instantiation{s.decl, args->second};
    Result<ast::BodySema> result = BodyAnalysis(*this, s.item, inst).implicit_default_constructor(s.decl);
    if (inst) synth_results_[i] = {std::move(result.demands), std::move(result.diags)};
    return synth_bodies_[i] = result.value;
  }
  const bool specialization = class_patterns_.contains(std::to_underlying(w_->entities.rec(s.decl.entity).scope));
  return synth_bodies_[i] = synthesize_body(s, specialization ? std::optional(end()) : std::nullopt);
}

// The body of an implicit copy constructor or destructor; a specialization's as of `point`.
ast::BodySema Program::synthesize_body(const Synthesized& s, std::optional<u32> point) {
  ast::Builder b(w_->ins, &arena_);
  std::vector<engine::Diagnostic> diags;  // none: the class was analysed
  AtItem q(*this, s.item, true);
  q.own_class_complete = true;
  sema::Sema sm(*w_, b, q, diags, id(s.item), 0);
  EntityId cls = w_->entities.rec(s.decl.entity).scope;
  q.at_point = point;
  sm.current_class = cls;
  sm.this_type = this_type(s.decl);
  Ex root;
  if (s.kind == SpecialMember::copy_constructor) {
    // A copy that cannot be formed leaves no body: code generation reports it.
    root = copy_constructor_root(sm, cls, s.decl, /*move=*/false);
  } else {
    Ex body = sm.node(ast::Compound{b.list({})}, 0, 0);
    root = BodyAnalysis::destructor_body(sm, cls, body);
  }
  std::vector<ast::LocalRec> locals(sm.locals().begin(), sm.locals().end());
  return b.commit(ast::BodySema{root.id, b.seq(std::span<const ast::LocalRec>(locals)),
                                                   b.seq(std::span<const ast::ExpansionRec>{}), b.seq(std::span<const u32>{}),
                                                   QualType{}, 0, b.seq(std::span<const ast::ClosureDef>{})});
}

const Result<ast::BodySema>& Program::analyze_body(u32 item) {
  if (!body_cells_[item]) body_cells_.at(item) = BodyAnalysis(*this, item).run();
  return *body_cells_[item];
}

// ---------------------------------------------------------------- instantiation (#88)

std::optional<std::vector<ast::TemplateArg>> Program::substitute_partial_args(
    u32 item, u32 point, std::span<const ast::TemplateParamSema> params, std::span<const ast::TemplateArg> pattern,
    sema::Bindings args) {
  std::vector<engine::Diagnostic> sink;
  ast::Builder b(w_->ins, &arena_);
  AtItem q(*this, item, false);
  q.at_point = point;
  sema::Sema s(*w_, b, q, sink, id(item), 0);
  auto replay = partial_replays_.find(item);
  if (replay == partial_replays_.end()) return s.templates().substitute_args(pattern, args);

  // The canonical type can lose a dependent decltype operand or alias argument. A dependent
  // qualified type also needs access checking. Re-analyse the written arguments with the deduced
  // bindings so these checks run at substitution ([temp.deduct.general]).
  const PartialReplay& source = replay->second;
  const items::Item& it = items_->items[item];
  Parser ps(*r_, it.begin, it.begin + it.decl_length(), s);
  ps.set_questions(q);
  ps.substituting_partial_arguments = true;
  ps.seek(it.begin + source.begin);
  q.instantiation_calls = source.dependent_calls;
  s.template_scopes.emplace_back(params.begin(), params.end());
  s.template_args = std::move(args);
  std::optional<std::vector<ast::TemplateArg>> back;
  try {
    if (auto written = ps.template_argument_list()) back = s.template_arguments(source.primary, *written, source.begin);
  } catch (const TooDeep&) {
    // The parser diagnosed the stack limit in this operand.
  }
  if (s.has_error_since(0)) back.reset();
  for (const engine::Diagnostic& d : sink) {
    // Only immediate-context errors make a candidate fail silently. Instantiations triggered
    // during this check record their own diagnostics in their own cells.
    if ((sema::survives_substitution(d.id) || d.id == sema::diag_id(Diag::nested_too_deeply)) &&
        !std::ranges::contains(end_diags_, d)) end_diags_.push_back(d);
  }
  return back;
}

bool Program::instantiate_base(EntityId specialization, const ClassBasePattern& pattern, u32 item, u32 point,
                               std::span<const ast::TemplateParamSema> params, const sema::Bindings& args,
                               std::vector<sema::BaseRec>& out) {
  const QualType type = pattern.base.type;
  const bool dependent = w_->types.is_dependent(type);
  if (!pattern.base.is_pack_expansion && !dependent && !pattern.replay) {
    out.push_back(sema::BaseRec{w_->types.class_of(type), pattern.base.access, false, bool(pattern.base.is_virtual)});
    return true;
  }

  std::vector<engine::Diagnostic> sink;
  ast::Builder b(w_->ins, &arena_);
  AtItem q(*this, item, false);
  q.at_point = point;
  sema::Sema s(*w_, b, q, sink, id(item), 0);
  const bool member_class = named_nested_class(item);
  if (member_class) {
    // The base-clause is in the owner's scope. The owner can still be declaring
    // members if a later by-value field is what requires this class to be complete.
    q.instantiating = w_->entities.rec(specialization).scope;
    q.defining_member_class = specialization;
    s.current_class = q.instantiating;
  }
  // A member class template's base-clause is in its class's scope too ([temp.mem]/1); a class
  // template's specialization replays its members as a nested class's are.
  const bool member_template = member_class_template(item) || outer_heads_.contains(item);
  if (member_template) {
    const EntityId owner = w_->entities.rec(specialization).scope;
    if (class_patterns_.contains(std::to_underlying(owner))) q.instantiating = owner;
    s.current_class = owner;
  }
  auto flush = [&](bool failed) {
    if (q.observed_class_assertion_failure) failed_class_assertions_.insert(specialization);
    else if (q.observed_type_trait_failure) failed_type_trait_instantiations_.insert(specialization);
    else if (member_class && failed && s.has_error_since(0)) failed_member_class_instantiations_.insert(specialization);
    for (engine::Diagnostic& d : sink) {
      if (sema::is_type_trait_failure(d.id)) failed_type_trait_instantiations_.insert(specialization);
      if (!std::ranges::contains(end_diags_, d)) end_diags_.push_back(std::move(d));
    }
  };
  auto restore_scopes = [&] {
    s.template_scopes.clear();
    if (auto l = local_instances_.find(std::to_underlying(specialization));
        l != local_instances_.end() && l->second.block && !l->second.block->template_scopes.empty()) {
      s.template_scopes = l->second.block->template_scopes;
    } else {
      if (member_template) s.template_scopes = enclosing_heads(item);
      s.template_scopes.emplace_back(params.begin(), params.end());
    }
    s.template_args = args;
  };
  if (pattern.base.is_pack_expansion) {
    std::optional<std::size_t> n;
    std::vector<std::pair<u16, u16>> pack_refs;
    pack_refs.reserve(pattern.packs.size());
    for (const sema::PackRef& r : pattern.packs) {
      pack_refs.emplace_back(r.depth, r.index);
      auto a = args.at(r.depth, r.index);
      if (!a || a->kind != ast::TemplateArgKind::pack) {
        s.diag(pattern.begin, Diag::base_substitution, type);
        n.reset();
        break;
      }
      const std::size_t m = w_->ins.seqs.size(a->elems);
      if (n && *n != m) {
        s.diag(pattern.begin, Diag::pack_length_mismatch);
        n.reset();
        break;
      }
      n = m;
    }
    if (!n) {
      flush(true);
      return false;
    }
    for (std::size_t i = 0; i < *n; ++i) {
      const std::size_t diags_before = s.diag_count();
      std::optional<QualType> substituted;
      if (pattern.replay) {
        const items::Item& it = items_->items[item];
        Parser ps(*r_, it.begin, it.begin + pattern.end, s);
        ps.set_questions(q);
        q.type_trait_demand = point;
        ps.seek(it.begin + pattern.begin);
        restore_scopes();
        s.begin_pattern();
        s.push_frame(pattern.packs, u32(i));
        try {
          DeclSpec spec = ps.decl_specifiers();
          if (spec.ok && spec.has_type && ps.at_end()) substituted = spec.type;
        } catch (const TooDeep&) {
          // The parser has already diagnosed the resource limit.
        }
        s.pop_frame();
        s.end_element(pattern.packs);
      } else {
        sema::Bindings elem_args = s.templates().element(args, i, pack_refs);
        substituted = s.templates().substitute(type, elem_args);
      }
      if (!substituted && !s.has_error_since(diags_before) && !q.observed_type_trait_failure)
        s.diag(pattern.begin, Diag::base_substitution, type);
      std::optional<EntityId> base;
      if (substituted && !s.has_error_since(diags_before) && !q.observed_type_trait_failure)
        base = complete_base_class(s, *substituted, pattern.begin);
      if (!base) {
        flush(true);
        return false;
      }
      out.push_back(sema::BaseRec{*base, pattern.base.access, true, bool(pattern.base.is_virtual)});
    }
    flush(false);
    return true;
  }

  std::optional<QualType> substituted;
  if (pattern.replay) {
    // An alias can discard an argument whose written type must still substitute ([temp.alias]).
    const items::Item& it = items_->items[item];
    Parser ps(*r_, it.begin, it.begin + pattern.end, s);
    ps.set_questions(q);
    q.type_trait_demand = point;
    ps.seek(it.begin + pattern.begin);
    restore_scopes();
    try {
      DeclSpec spec = ps.decl_specifiers();
      if (spec.ok && spec.has_type && ps.at_end()) substituted = spec.type;
    } catch (const TooDeep&) {
      // The parser has already diagnosed the resource limit.
    }
  } else {
    substituted = s.templates().substitute(type, args);
  }
  if (!substituted && !s.has_error_since(0) && !q.observed_type_trait_failure)
    s.diag(pattern.begin, Diag::base_substitution, type);
  // A nondependent base's completeness was checked at the definition, even if its spelling
  // has dependent arguments whose validity must be checked here.
  std::optional<EntityId> base;
  if (substituted && !s.has_error_since(0) && !q.observed_type_trait_failure)
    base = dependent ? complete_base_class(s, *substituted, pattern.begin) : std::optional(w_->types.class_of(type));
  flush(!base);
  if (!base) return false;
  out.push_back(sema::BaseRec{*base, pattern.base.access, dependent, bool(pattern.base.is_virtual)});
  return true;
}

const sema::ClassRec* Program::instantiate_class(EntityId spec, u32 point) {
  const u32 key = std::to_underlying(spec);
  // This unit's instantiation: its member records, member patterns and diagnostics are the
  // unit's, even when another unit published the class's record first (#156).
  // Instantiated already: complete at points after its pattern's definition, wherever it was
  // first needed.
  if (classes_instantiated_.contains(key)) return point > last_member(class_patterns_.at(key)) ? classes_.find(spec) : nullptr;
  const sema::EntityRec rec = w_->entities.rec(spec);
  if (failed_class_assertions_.contains(spec) || failed_type_trait_instantiations_.contains(spec)) return nullptr;
  if (w_->types.is_dependent(w_->types.class_type(spec)) || classes_instantiating_.contains(key) || partial_matching_.contains(key))
    return nullptr;
  // Its pattern: the partial specialization that matches it, else the template's definition.
  std::optional<Chosen> partial = choose_partial(spec, point);
  if (partial && (partial->ambiguous || !partial->defined)) {
    if (partial->ambiguous) ambiguous_partial(spec, point);
    return nullptr;
  }
  ensure_declared(rec.templ, point);
  auto t = class_templates_.find(std::to_underlying(rec.templ));
  std::optional<u32> outside;
  if (!partial && t == class_templates_.end()) outside = out_of_class_member_template(rec.templ, point);
  if (!partial && t == class_templates_.end() && !outside) return nullptr;
  const u32 k = partial ? partial->item : outside ? *outside : t->second;
  // Defined before the point ([temp.inst]/2): not inside its own definition, which is not complete there.
  if (point <= last_member(k)) return nullptr;
  // Not inside its own template's definition, which is not complete there ([temp.inst]/2).
  if (std::ranges::find(running_, class_def_key(k)) != running_.end() || std::ranges::find(running_, k) != running_.end())
    return nullptr;
  // [temp.inst]/16: nested instantiations are limited, as functions' are.
  if (too_deep(classes_instantiating_.size(), k)) return nullptr;
  class_def(k);  // the pattern, analysed as the current instantiation's
  ast::DeclSema head = w_->ins.seqs.at(item_sema(k).value.decls, 0);
  std::vector<ast::TemplateParamSema> params = w_->ins.seqs.elements(head.template_params);
  sema::Bindings args = partial ? partial->args : sema::Bindings::of(params.empty() ? 0 : params[0].depth, rec.args);
  // A member class template of a class template's specialization: its class's arguments bind
  // the outer levels ([temp.mem]/1).
  if (const auto outer = class_args_.find(std::to_underlying(w_->entities.rec(rec.templ).scope));
      outer != class_args_.end())
    for (std::size_t level = 0; level < outer->second.levels.size() && level < args.levels.size(); ++level)
      if (args.levels[level].empty()) args.levels[level] = outer->second.levels[level];
  return replay_class(spec, k, point, params, args);
}

// [temp.inst]/3: instantiating the enclosing class supplies the member declaration. Only
// a demand for completeness replays its definition with the enclosing arguments bound.
const sema::ClassRec* Program::instantiate_member_class(EntityId cls, u32 point) {
  const u32 key = std::to_underlying(cls);
  if (failed_class_assertions_.contains(cls) || failed_type_trait_instantiations_.contains(cls) ||
      failed_member_class_instantiations_.contains(cls) || classes_instantiating_.contains(key)) return nullptr;
  // Its pattern: the definition in the class template, or one outside it.
  std::optional<u32> pattern;
  if (const auto p = class_patterns_.find(key); p != class_patterns_.end()) pattern = p->second;
  else pattern = out_of_class_member_class(cls, point);
  if (!pattern) return nullptr;
  const u32 k = *pattern;
  if (point <= last_member(k)) return nullptr;
  if (classes_instantiated_.contains(key)) return classes_.find(cls);
  if (too_deep(classes_instantiating_.size(), k)) return nullptr;
  const EntityId owner = w_->entities.rec(cls).scope;
  const auto& args = class_args_.at(std::to_underlying(owner));
  class_def(k);
  if (const auto outside = member_class_heads_.find(k); outside != member_class_heads_.end())
    return replay_class(cls, k, point, outside->second, args);
  const auto heads = enclosing_heads(k);
  return replay_class(cls, k, point, heads.front(), args);
}

std::optional<u32> Program::out_of_class_member_class(EntityId cls, u32 point) {
  const sema::EntityRec& r = w_->entities.rec(cls);
  if (r.kind != sema::EntityKind::class_ || r.templ != EntityId::none || r.scope == EntityId::none) return std::nullopt;
  const sema::EntityRec& o = w_->entities.rec(r.scope);
  if (o.kind != sema::EntityKind::class_ || o.templ == EntityId::none || !class_args_.contains(std::to_underlying(r.scope)))
    return std::nullopt;
  // The member of the primary template's current instantiation that it is ([temp.inst]/3).
  const auto t = class_templates_.find(std::to_underlying(o.templ));
  if (t == class_templates_.end() || class_patterns_.at(std::to_underlying(r.scope)) != t->second) return std::nullopt;
  const auto current = class_entities_.find(t->second);
  if (current == class_entities_.end()) return std::nullopt;
  const EntityId member = w_->entities.entity({.kind = sema::EntityKind::class_, .name = r.name, .scope = current->second});
  ensure_declared(member, point);
  const auto definition = class_items_.find(std::to_underlying(member));
  if (definition == class_items_.end() || !member_class_heads_.contains(definition->second)) return std::nullopt;
  return definition->second;
}

std::optional<u32> Program::out_of_class_member_template(EntityId templ, u32 point) {
  const sema::EntityRec& r = w_->entities.rec(templ);
  if (r.kind != sema::EntityKind::class_template || r.scope == EntityId::none) return std::nullopt;
  const sema::EntityRec& o = w_->entities.rec(r.scope);
  if (o.kind != sema::EntityKind::class_ || o.templ == EntityId::none || !class_args_.contains(std::to_underlying(r.scope)))
    return std::nullopt;
  // The member template of the primary template's current instantiation that it is ([temp.inst]/3).
  const auto t = class_templates_.find(std::to_underlying(o.templ));
  if (t == class_templates_.end() || class_patterns_.at(std::to_underlying(r.scope)) != t->second) return std::nullopt;
  const auto current = class_entities_.find(t->second);
  if (current == class_entities_.end()) return std::nullopt;
  const sema::ClassRec* pattern = classes_.find(current->second);
  if (!pattern) return std::nullopt;
  const auto member = std::ranges::find_if(pattern->alias_templates, [&](const sema::NestedType& n) {
    return n.name == r.name && w_->entities.rec(n.entity).kind == sema::EntityKind::class_template;
  });
  if (member == pattern->alias_templates.end()) return std::nullopt;
  ensure_declared(member->entity, point);
  const auto definition = class_templates_.find(std::to_underlying(member->entity));
  if (definition == class_templates_.end() || !outer_heads_.contains(definition->second)) return std::nullopt;
  return definition->second;
}

const sema::ClassRec* Program::replay_class(EntityId spec, u32 k, u32 point,
                                          std::span<const ast::TemplateParamSema> params, const sema::Bindings& args) {
  const u32 key = std::to_underlying(spec);
  classes_instantiating_.insert(key);
  std::vector<sema::BaseRec> bases;
  if (auto p = class_base_patterns_.find(k); p != class_base_patterns_.end()) {
    bool dependent = false;
    for (const ClassBasePattern& pattern : p->second) {
      std::vector<sema::BaseRec> expanded;
      if (!instantiate_base(spec, pattern, k, point, params, args, expanded)) {
        classes_instantiating_.erase(key);
        return nullptr;
      }
      if (pattern.base.is_pack_expansion) dependent = true;
      for (const sema::BaseRec& base : expanded) {
        // [class.mi]/3: a class is a direct base at most once, which substitution can break.
        if (std::ranges::contains(bases, base.cls, &sema::BaseRec::cls)) {
          const QualType type = w_->types.class_type(base.cls);
          const engine::Diagnostic diag{engine::Loc{std::to_underlying(id(k)), pattern.begin},
                                        sema::diag_id(sema::Diag::duplicate_base),
                                        {engine::DiagArg{std::to_underlying(type), w_->types.fp(type)}}};
          if (!std::ranges::contains(end_diags_, diag)) end_diags_.push_back(diag);
          classes_instantiating_.erase(key);
          return nullptr;
        }
        bases.push_back(base);
        dependent |= base.dependent_in_pattern;
      }
    }
    if (!dependent) set_bases(spec, bases);
  }
  if (!bases.empty()) instantiating_bases_.insert_or_assign(spec, bases);
  class_args_.emplace(key, args);
  class_patterns_.emplace(key, k);
  class_points_.emplace(key, point);
  // Each member item's declaration part, again, with the arguments bound: the members of `spec`,
  // asked at the point of instantiation ([temp.point]).
  bool member_declarations_valid = true;
  bool can_complete = true;
  ClassContent c = class_content(k, [&](u32 m) -> const ast::ItemSema& {
    auto cell_key = std::pair(m, key);
    const auto& written = item_sema(m);
    member_declarations_valid &= sema::no_errors(written.diags);
    const bool assertion = class_assertion(m);
    can_complete &= !items_with_failed_assertion_dependencies_.contains(m);
    if (assertion) can_complete &= valid_class_assertion(written);
    if (!class_member_cells_.contains(cell_key)) {
      ItemAnalysis analysis(*this, m, ClassInstantiation{spec, args, point});
      Result<ast::ItemSema> cell = analysis.run();
      can_complete &= !analysis.class_assertion_failure();
      member_declarations_valid &= sema::no_errors(cell.diags);
      // What the definition diagnosed it says once, there.
      if (!assertion && !sema::no_errors(written.diags)) {
        cell.diags.clear();
      } else if (!written.diags.empty()) {
        std::erase_if(cell.diags, [&](const auto& diag) { return std::ranges::contains(written.diags, diag); });
      }
      class_member_cells_.emplace(cell_key, std::move(cell));
      class_member_order_.push_back(cell_key);
      // A later member can name a static member function whose return type only its own
      // instantiation tells ([dcl.spec.auto.general]/11), or call a constexpr one in its
      // declaration (`arr<int, rank()>`, #2647); other members wait for the whole class.
      for (const ast::DeclSema& d : w_->ins.seqs.elements(class_member_sema(m, spec).decls))
        if (d.entity != EntityId::none && d.kind == ast::DeclKind::function && (d.flags & sema::decl_flag::static_) &&
            !(d.flags & (sema::decl_flag::friend_ | sema::decl_flag::template_)) &&
            (w_->types.has_placeholder(d.type) || (d.flags & (sema::decl_flag::constexpr_ | sema::decl_flag::consteval_))))
          member_patterns_.emplace(std::to_underlying(d.entity), MemberOf{m, spec});
    }
    const auto& member = class_member_cells_.at(cell_key);
    member_declarations_valid &= sema::no_errors(member.diags);
    if (assertion) can_complete &= valid_class_assertion(member);
    return member.value;
  });
  classes_instantiating_.erase(key);
  instantiating_bases_.erase(spec);
  if (!can_complete) {
    failed_class_assertions_.insert(spec);
    return nullptr;
  }
  if (named_nested_class(k) && !member_declarations_valid) {
    failed_member_class_instantiations_.insert(spec);
    return nullptr;
  }
  classes_instantiated_.insert(key);
  for (const ast::MemberRec& m : c.members)
    if (const auto kind = w_->entities.rec(m.entity).kind; kind != sema::EntityKind::data_member && kind != sema::EntityKind::class_)
      member_patterns_.emplace(std::to_underlying(m.entity), MemberOf{index(m.decl.item), spec});
  // A friend function the class defines is instantiated from its item as members are
  // ([temp.inst]/4); the first specialization to define it does.
  for (const ast::MemberRec& f : c.adl_friends) {
    const u32 m = index(f.decl.item);
    if (befriended_template_items_.contains(m)) {
      befriended_templates_.emplace(std::to_underlying(f.entity), MemberOf{m, spec});
      continue;
    }
    auto [prior, fresh] = member_patterns_.emplace(std::to_underlying(f.entity), MemberOf{m, spec});
    // Two specializations that define one function redefine it ([basic.def.odr]/1, [temp.inst]/3).
    if (!fresh && prior->second.spec != spec) {
      u32 offset = 0;
      for (const items::DeclName& n : items_->items[m].names)
        if (n.ordinal == ast::number_of(f.decl.ord)) offset = n.offset;
      const ast::NameId name = w_->entities.rec(f.entity).name;
      end_diags_.push_back({engine::Loc{std::to_underlying(id(m)), offset}, sema::diag_id(sema::Diag::redefinition),
                            {{std::to_underlying(name), w_->ins.names.fp(name)}}});
    }
  }
  // Built whole, then published once (#156); the first publication wins.
  sema::ClassRec built;
  built.member_declarations_valid = member_declarations_valid;
  built.union_ = class_rec_is_union(k);
  built.unapplied_layout = has_unapplied_class_layout(k, c);
  built.bases = std::move(bases);
  built.fields = std::move(c.fields);
  built.members = std::move(c.statics);
  pend_member_defaults(built);
  built.types = std::move(c.nested);
  built.alias_templates = std::move(c.alias_templates);
  for (const ast::MemberRec& m : c.members) built.access.push_back({m.entity, m.access});
  introduce_members(spec, built, c.usings);
  built.friends = std::move(c.friends);
  built.adl_friends = std::move(c.adl_friends);
  if (const auto head = class_heads_.find(k); head != class_heads_.end()) built.is_final = head->second.is_final;
  // Classify the written declarations before special_members appends implicit ones, and after
  // their eligibility is known ([special]/6, [class.prop]/1).
  eligible_special_members(k, spec, built, point);
  if (member_declarations_valid) record_trivial_copyability(k, spec, built, point);
  std::vector<engine::Diagnostic> diags;
  special_members(k, spec, built, built.union_ || !built.bases.empty() ? &diags : nullptr, nullptr, point);
  for (engine::Diagnostic& d : diags)
    if (built.union_ || !std::ranges::contains(end_diags_, d)) end_diags_.push_back(std::move(d));
  pure_final_overriders(built, spec);
  diagnose_abstract_static_self_members(built, spec, end_diags_);
  complete_virtual_members(k, spec, built, c.members, member_declarations_valid);
  if (member_declarations_valid && !built.unapplied_layout)
    if (const auto alignment = instantiate_class_alignment(spec, k, point, built, params, args))
      built.explicit_alignment = *alignment;
  if (member_declarations_valid && !built.unapplied_layout && compatibility() != ast::Compatibility::clang) {
    ast::Builder dummy(w_->ins);
    std::vector<engine::Diagnostic> layout_diags;
    AtItem q(*this, k, true);
    sema::Sema layout_sema(*w_, dummy, q, layout_diags, id(k), 0);
    bool overflow = false;
    (void)layout_sema.record_layout(built, spec, &overflow);
    if (overflow) {
      const auto& source = items_->items[k];
      const u32 at = source.names.empty() ? 0 : source.names.front().offset;
      end_diags_.push_back({engine::Loc{std::to_underlying(id(k)), at}, sema::diag_id(sema::Diag::record_too_large), {}});
    }
  }
  built.defined = true;
  return &classes_.publish(spec, std::move(built), [&](sema::ClassRec& fresh) {
    // Its defaulted comparisons, as a non-template class's once complete ([class.compare.default]).
    if (member_declarations_valid) complete_defaulted_comparisons(spec, fresh, point);
    validate_dynamic_constructors(fresh);
  });
}

// The item that defines, outside its class, the member of a class template specialization that
// `spec` is: the definition of the current instantiation's member declared at the same place.
std::optional<u32> Program::out_of_class_definition(EntityId spec, MemberOf of, const std::map<u32, u32>* definitions) {
  if (!definitions) definitions = &definitions_;
  const Result<ast::ItemSema>& cell = class_member_cells_.at(std::pair(of.item, std::to_underlying(of.spec)));
  std::vector<ast::DeclSema> inst = w_->ins.seqs.elements(cell.value.decls);
  std::vector<ast::DeclSema> pattern = w_->ins.seqs.elements(item_sema(of.item).value.decls);
  for (std::size_t i = 0; i < inst.size() && i < pattern.size(); ++i) {
    if (inst[i].entity != spec) continue;
    ensure_declared(pattern[i].entity, end());
    auto def = definitions->find(std::to_underlying(pattern[i].entity));
    if (def != definitions->end()) return def->second;
  }
  return std::nullopt;
}

const Program::VarInstance* Program::variable_instance(EntityId v, u32 point,
                                                       std::optional<QualType> potential_constant_type,
                                                       std::optional<u32> diag_point) {
  const bool inclusive = diag_point && *diag_point < point;
  const u32 key = std::to_underlying(v);
  const sema::EntityRec& rec = w_->entities.rec(v);
  if (potential_constant_type &&
      ((rec.scope != EntityId::none && w_->entities.rec(rec.scope).kind != sema::EntityKind::namespace_) ||
       std::ranges::any_of(rec.args, [&](const ast::TemplateArg& arg) { return w_->arg_dependent(arg); })))
    return nullptr;
  auto qualifies = [&](const ast::DeclSema& pattern) {
    if (!potential_constant_type || (pattern.flags & sema::decl_flag::constexpr_)) return true;
    const QualType type = w_->types.canonical(*potential_constant_type);
    return w_->types.is_reference(type) ||
           (sema::Types::is_const(type) && !sema::Types::is_volatile(type) &&
            (w_->types.is_integral(type) || w_->types.is_enum(type)));
  };
  if (auto it = var_index_.find(key); it != var_index_.end()) {
    const VarInstance& cached = var_instances_[it->second];
    if (inclusive ? cached.item > point : cached.item >= point) return nullptr;
    if (potential_constant_type && !qualifies(w_->ins.seqs.at(item_sema(cached.item).value.decls, 0))) return nullptr;
    return &cached;
  }
  // The instance's record, once its item is analysed.
  auto record = [&](u32 k, ItemAnalysis& analysis, Result<ast::ItemSema> cell) -> const VarInstance* {
    var_instantiating_.erase(key);
    // What the definition diagnosed it says once, there.
    const auto& pattern_diags = item_sema(k).diags;
    if (!sema::no_errors(pattern_diags))
      cell.diags.clear();
    else if (!pattern_diags.empty())
      std::erase_if(cell.diags, [&](const auto& diag) { return std::ranges::contains(pattern_diags, diag); });
    const bool diagnosed_failure = analysis.variable_instantiation_failure() ||
                                    !sema::no_errors(cell.diags) || !sema::no_errors(pattern_diags);
    if (analysis.type_trait_failure() || std::ranges::any_of(cell.diags, [](const auto& d) {
          return sema::is_type_trait_failure(d.id);
        })) failed_type_trait_instantiations_.insert(v);
    var_index_.emplace(key, var_instances_.size());
    var_instances_.push_back({v, k, std::move(cell), diagnosed_failure});
    return &var_instances_.back();
  };
  if (rec.kind == sema::EntityKind::variable && rec.templ == EntityId::none) {
    // A static data member of a class template specialization, defined outside the class
    // ([temp.static]): the definition of the current instantiation's member declared at the same
    // place, analysed with the class's arguments bound when the member is used ([temp.inst]/4).
    auto member = member_patterns_.find(key);
    if (member == member_patterns_.end() || is_lazy_member(v) || var_instantiating_.contains(key) ||
        explicitly_specialized(v, point))
      return nullptr;
    const auto k = out_of_class_definition(v, member->second, &static_member_definitions_);
    auto outer = class_args_.find(std::to_underlying(member->second.spec));
    if (!k || *k >= point || outer == class_args_.end() || too_deep(var_instantiating_.size(), *k)) return nullptr;
    const Result<ast::ItemSema>& in_class = class_member_cells_.at(std::pair(member->second.item, std::to_underlying(member->second.spec)));
    std::optional<ast::DeclSema> decl;
    for (const ast::DeclSema& d : w_->ins.seqs.elements(in_class.value.decls))
      if (d.entity == v) decl = d;
    if (!decl || !sema::no_errors(in_class.diags)) return nullptr;
    var_instantiating_.insert(key);
    ItemAnalysis analysis(*this, *k, VarInstantiation{v, outer->second, point, std::nullopt, decl});
    Result<ast::ItemSema> cell = analysis.run();
    return record(*k, analysis, std::move(cell));
  }
  if (rec.kind != sema::EntityKind::variable || rec.templ == EntityId::none || var_instantiating_.contains(key) || partial_matching_.contains(key) ||
      explicitly_specialized(v, point))
    return nullptr;
  // Its pattern, a partial specialization that matches it or the template, must be defined before
  // the point, as a variable must ([expr.const]).
  std::optional<Chosen> partial = choose_partial(v, point);
  if (partial && partial->ambiguous) {
    ambiguous_partial(v, diag_point.value_or(point));
    return nullptr;
  }
  ensure_declared(rec.templ, point);
  auto t = var_templates_.find(std::to_underlying(rec.templ));
  // A static data member template of a class template specialization defined outside the class
  // ([temp.mem]/1): the definition of the current instantiation's member template.
  std::optional<u32> outside;
  if (!partial && t == var_templates_.end())
    if (auto mt = member_patterns_.find(std::to_underlying(rec.templ)); mt != member_patterns_.end())
      outside = out_of_class_definition(rec.templ, mt->second, &var_templates_);
  if (!partial && !outside && (t == var_templates_.end() || (inclusive ? t->second > point : t->second >= point)))
    return nullptr;
  if (outside && (inclusive ? *outside > point : *outside >= point)) return nullptr;
  if (partial && !partial->defined) return nullptr;
  const u32 k = partial ? partial->item : outside ? *outside : t->second;
  // [temp.inst]/16: nested instantiations are limited, as functions' are.
  if (too_deep(var_instantiating_.size(), k)) return nullptr;
  ast::DeclSema tmpl = w_->ins.seqs.at(item_sema(k).value.decls, 0);
  if (!qualifies(tmpl)) return nullptr;
  std::vector<ast::TemplateParamSema> head = w_->ins.seqs.elements(tmpl.template_params);
  const sema::u16 depth = head.empty() ? 0 : head[0].depth;
  sema::Bindings args = partial ? partial->args : sema::Bindings::of(depth, rec.args);
  // A static data member template of a class template specialization ([temp.mem]): the class's
  // arguments bind the enclosing levels, and its member item is analysed as the class's.
  const EntityId owner = w_->entities.rec(rec.templ).scope;
  std::optional<ClassInstantiation> of_class;
  if (auto outer = class_args_.find(std::to_underlying(owner)); outer != class_args_.end()) {
    sema::Bindings all = outer->second;
    all.levels.resize(depth + 1);
    all.levels[depth] = args.levels[depth];
    args = std::move(all);
    if (items_->items[k].parent != items::none && items_->items[items_->items[k].parent].kind == ItemKind::class_def)
      of_class = ClassInstantiation{owner, outer->second, point};
  }
  var_instantiating_.insert(key);
  VarInstantiation var{v, std::move(args), point, partial ? std::nullopt : std::optional(tmpl)};
  std::optional<ItemAnalysis> analysing;
  if (of_class) analysing.emplace(*this, k, *of_class, std::move(var));
  else analysing.emplace(*this, k, std::move(var));
  ItemAnalysis& analysis = *analysing;
  Result<ast::ItemSema> cell = analysis.run();
  return record(k, analysis, std::move(cell));
}

const Program::Instance* Program::instance(EntityId spec, u32 point) {
  const u32 key = std::to_underlying(spec);
  if (auto it = instance_index_.find(key); it != instance_index_.end()) return &instances_[it->second];
  if (instantiating_.contains(key)) return nullptr;  // its own constant evaluation (#88 follow-up)
  if (explicitly_specialized(spec, point)) return nullptr;  // defined, or not, by its explicit specialization
  const sema::EntityRec& rec = w_->entities.rec(spec);
  // A template is no function: only its specializations are instantiated ([temp.inst]).
  if (rec.kind == sema::EntityKind::function_template) return nullptr;
  // A member function of a class template specialization ([temp.inst]/4): its pattern is its
  // member item, defined in the class.
  auto member = member_patterns_.find(key);
  if (member == member_patterns_.end() && rec.templ == EntityId::none) return nullptr;
  if (member != member_patterns_.end() && defaulted_special_member(spec)) return nullptr;  // synthesized
  if (member == member_patterns_.end()) ensure_declared(rec.templ, point);
  auto def = member != member_patterns_.end() ? definitions_.end() : definitions_.find(std::to_underlying(rec.templ));
  // A member template of a class template specialization defined outside the class: the
  // definition of the current instantiation's member template at the same place ([temp.mem]/1).
  std::optional<u32> outside;
  if (member == member_patterns_.end() && def == definitions_.end())
    if (auto mt = member_patterns_.find(std::to_underlying(rec.templ)); mt != member_patterns_.end())
      outside = out_of_class_definition(rec.templ, mt->second);
  if (member == member_patterns_.end() && def == definitions_.end() && !outside) return nullptr;  // declared only
  u32 decl_item = member != member_patterns_.end() ? member->second.item : 0;
  u32 body_item = decl_item;
  if (member != member_patterns_.end() && !items_->items[decl_item].has_body()) {
    // Defined outside the class ([temp.mem.func]): the definition of the current instantiation's
    // member at the same place in the class.
    auto out = out_of_class_definition(spec, member->second);
    if (!out) return nullptr;
    body_item = *out;
  }
  const u32 k = member != member_patterns_.end() ? body_item : outside ? *outside : def->second;
  if (!member_body_ready(k)) return nullptr;
  // [temp.inst]/16: instantiations nested through constant evaluation are limited as the END
  // worklist's are; the limit is reported once, at the template.
  if (too_deep(instantiating_.size(), k)) return nullptr;
  if (member != member_patterns_.end()) {
    // Its declaration is the one the class's instantiation made; the class's arguments are bound.
    EntityId cls = member->second.spec;
    const Result<ast::ItemSema>& cell = class_member_cells_.at(std::pair(decl_item, std::to_underlying(cls)));
    std::optional<ast::DeclSema> decl;
    for (const ast::DeclSema& d : w_->ins.seqs.elements(cell.value.decls))
      if (d.entity == spec) decl = d;
    if (!decl) return nullptr;
    *decl = completed_declaration(*decl);
    // A declared specialization through `extern template` ([temp.inst]/1): a member defined in
    // its class is inline ([class.mfct]/1), and so instantiated still.
    if (k != decl_item && !(decl->flags & (sema::decl_flag::inline_ | sema::decl_flag::constexpr_ | sema::decl_flag::consteval_)) &&
        !w_->types.has_placeholder(w_->types.rec(decl->type).inner) && instantiation_declared(spec, point))
      return nullptr;
    // Defined outside the class: its body names the definition's parameters, of the types the
    // class's instantiation gave them ([dcl.fct]/9).
    if (k != decl_item && w_->ins.seqs.size(item_sema(k).value.decls) > 0) {
      std::vector<ast::ParamSema> params = w_->ins.seqs.elements(decl->params);
      std::vector<ast::ParamSema> named = w_->ins.seqs.elements(w_->ins.seqs.at(item_sema(k).value.decls, 0).params);
      // A function parameter pack of the definition names all its elements ([temp.variadic]/8).
      std::size_t i = 0;
      for (const ast::ParamSema& n : named) {
        if (w_->types.kind(n.type) == sema::TypeKind::pack_expansion) {
          for (; i < params.size() && (params[i].flags & sema::param_flag::pack_element); ++i) params[i].name = n.name;
          continue;
        }
        if (i < params.size()) params[i++].name = n.name;
      }
      decl->params = w_->ins.intern_seq(std::span<const ast::ParamSema>(params));
    }
    sema::Bindings args = class_args_.at(std::to_underlying(cls));
    Instance in{spec, k, *decl, {}, false};
    in.body.value.tree = NodeId::none;  // until analysed: a default NodeId is a real node
    if (!sema::no_errors(cell.diags) || !sema::no_errors(analyze_body(k).diags)) {
      in.failed = true;
    } else {
      instantiating_.insert(key);
      in.body = BodyAnalysis(*this, k, Instantiation{*decl, std::move(args)}).run();
      instantiating_.erase(key);
      if (in.body.value.deduced) in.decl.type = in.body.value.deduced_type;
    }
    instance_index_.emplace(key, instances_.size());
    instances_.push_back(std::move(in));
    instance_order_.push_back(&instances_.back());
    return &instances_.back();
  }
  ast::DeclSema tmpl = w_->ins.seqs.at(item_sema(k).value.decls, 0);
  // A declared specialization through `extern template` ([temp.inst]/1).
  if (!(tmpl.flags & (sema::decl_flag::inline_ | sema::decl_flag::constexpr_ | sema::decl_flag::consteval_)) &&
      !w_->types.has_placeholder(w_->types.rec(tmpl.type).inner) && instantiation_declared(spec, point))
    return nullptr;
  std::vector<ast::TemplateParamSema> head = w_->ins.seqs.elements(tmpl.template_params);
  const sema::u16 depth = head.empty() ? 0 : head[0].depth;
  sema::Bindings args = sema::Bindings::of(depth, rec.args);
  // A member template of a class template specialization ([temp.mem]): the class's arguments
  // bind the enclosing levels.
  // A friend template of a class template specialization: that specialization's (#259).
  auto outer = class_args_.find(std::to_underlying(w_->entities.rec(rec.templ).scope));
  if (auto friend_of = member_patterns_.find(std::to_underlying(rec.templ)); outer == class_args_.end() && friend_of != member_patterns_.end())
    outer = class_args_.find(std::to_underlying(friend_of->second.spec));
  if (outer != class_args_.end()) {
    sema::Bindings all = outer->second;
    all.levels.resize(depth + 1);
    all.levels[depth] = args.levels[depth];
    args = std::move(all);
  }
  // The specialization's declaration: the template's, with the arguments substituted ([temp.inst]).
  // Every handle in it is interned already.
  ast::DeclSema decl = tmpl;
  decl.entity = spec;
  decl.type = rec.type;
  decl.flags = sema::u16(decl.flags & ~sema::decl_flag::template_);
  decl.template_params = w_->ins.intern_seq(std::span<const ast::TemplateParamSema>{});
  instantiating_.insert(key);
  struct Instantiating {
    std::set<u32>& active;
    u32 key;
    ~Instantiating() { active.erase(key); }
  } instantiating{instantiating_, key};
  AtItem parameter_questions(*this, k, false);
  parameter_questions.at_point = point;
  std::vector<engine::Diagnostic> parameter_diagnostics;
  ast::Builder parameter_builder(w_->ins, &arena_);
  sema::Sema parameter_sema(*w_, parameter_builder, parameter_questions, parameter_diagnostics, id(k), 0);
  sema::Templates t = templates();
  // A value-dependent argument in a parameter's type is evaluated as the call's deduction did
  // (#2163): otherwise the parameter kept the template's dependent type, and the body with it.
  {
    const sema::Templates values = parameter_sema.templates();
    t.class_definition = values.class_definition;
    t.member_type = values.member_type;
    t.member_template = values.member_template;
    t.call_constant = values.call_constant;
    t.member_constant = values.member_constant;
    t.concept_constant = values.concept_constant;
    t.operator_constant = values.operator_constant;
    t.layout_constant = values.layout_constant;
    t.satisfied_constraint = values.satisfied_constraint;
    t.variable_specialization_type = values.variable_specialization_type;
    t.array_extent_fits = values.array_extent_fits;
  }
  // A deferred alias in a parameter's type is read again with the bound arguments ([temp.alias]/2).
  t.alias_type = [&parameter_sema](const ast::DeclSema& alias, std::span<const ast::TemplateArg> args,
                                   const sema::Bindings& b, sema::AliasSubstitution use) {
    return parameter_sema.substitute_alias(alias, args, b, 0, use);
  };
  std::vector<ast::ParamSema> params;
  // A parameter's type is adjusted again after substitution ([dcl.fct]/5): an array or function
  // becomes a pointer; the body's object keeps its cv-qualifiers. A function parameter pack is a
  // parameter for each element ([temp.variadic]/8).
  sema::Types& ty = w_->types;
  auto adjusted = [&](ast::ParamSema p) {
    p.type = adjusted_parameter_type(ty, p.type);
    return p;
  };
  for (ast::ParamSema p : w_->ins.seqs.elements(tmpl.params)) {
    if (ty.kind(p.type) == sema::TypeKind::pack_expansion) {
      for (const ast::TemplateArg& x : t.substitute_expansion(t.type_arg(p.type), args).value_or(std::vector<ast::TemplateArg>{})) {
        ast::ParamSema e = p;
        e.type = x.type;
        e.flags = u16(e.flags | sema::param_flag::pack_element);
        params.push_back(adjusted(e));
      }
      continue;
    }
    p.type = t.substitute(p.type, args).value_or(p.type);
    params.push_back(adjusted(p));
  }
  decl.params = w_->ins.intern_seq(std::span<const ast::ParamSema>(params));
  Instance in{spec, k, decl, {}, false};
  in.body.value.tree = NodeId::none;  // until analysed: a default NodeId is a real node
  // A definition with errors was diagnosed; its instantiations say nothing more.
  if (!sema::no_errors(analyze_body(k).diags)) {
    in.failed = true;
  } else {
    BodyAnalysis analysis(*this, k, Instantiation{decl, std::move(args)});
    in.body = analysis.run();
    if (analysis.escalated_immediate()) in.decl.flags |= sema::decl_flag::consteval_;
    if (in.body.value.deduced) in.decl.type = in.body.value.deduced_type;
  }
  in.body.diags.append_range(std::move(parameter_diagnostics));
  instance_index_.emplace(key, instances_.size());
  instances_.push_back(std::move(in));
  instance_order_.push_back(&instances_.back());
  return &instances_.back();
}

// The entities a tree names, in tree order.
void Program::references(NodeId n, std::vector<EntityId>& out) const {
  if (n == NodeId::none || w_->ins.ast.is<ast::ConstantProbe>(n)) return;
  ast::dispatch<ast::Nodes>(ast::kind_of(n), [&]<class T>(std::type_identity<T>) {
    T v = w_->ins.ast.get<T>(n);
    ast::for_each_ref(v, [&]<class H>(H& h) {
      if constexpr (std::is_same_v<H, EntityId>) {
        if (h != EntityId::none) out.push_back(h);
      } else if constexpr (std::is_same_v<H, NodeId>) {
        references(h, out);
      } else if constexpr (std::is_same_v<H, ast::ChildList>) {
        for (ast::Child c : w_->ins.ast.children(h)) references(c.id, out);
      } else if constexpr (std::is_same_v<H, ConstId>) {
        references(h, out);
      }
    });
  });
}

void Program::references(ConstId value, std::vector<EntityId>& out) const {
  if (value == ConstId::none) return;
  const auto& values = w_->ins.values;
  if (values.is<ast::VLvalue>(value)) {
    const ConstId base = values.get<ast::VLvalue>(value).base;
    if (values.is<ast::VEntity>(base)) out.push_back(values.get<ast::VEntity>(base).entity);
  } else if (values.is<ast::VAggregate>(value)) {
    for (ConstId element : w_->ins.seqs.elements(values.get<ast::VAggregate>(value).elems))
      references(element, out);
  }
}

void Program::part_references(NodeId root, ast::SeqId<ast::ClosureDef> closures, std::vector<EntityId>& out) const {
  references(root, out);
  for (const auto& closure : w_->ins.seqs.elements(closures)) {
    if (!sema::Sema::closure_has_code(*w_, closure)) continue;
    references(closure.body, out);
    references(closure.invoker_body, out);
    references(closure.conversion_body, out);
  }
}

// A potentially-constant variable named by a surviving expression needs its definition for
// constant evaluation ([temp.inst]/7, [expr.const]), even when the expression is read at run
// time. Visit committed ordinary namespace items and bodies before moving to the next source
// item so a later constant evaluation cannot choose their specialization's context instead.
void Program::instantiate_variable_demands(std::span<const sema::Demand> demands, u32 point) {
  struct Pending {
    sema::Demand demand;
    u32 depth;
  };
  std::vector<Pending> work;
  auto enqueue = [&](std::span<const sema::Demand> ds, u32 depth) {
    for (const sema::Demand& d : ds)
      if (d.variable_type) work.push_back({d, depth});
  };
  enqueue(demands, 1);
  std::set<EntityId> seen;
  for (std::size_t i = 0; i < work.size(); ++i) {
    const auto [d, depth] = work[i];
    // Leave depth-limit diagnostics to the END worklist, with its original demand chain.
    if (depth > instantiation_limit || !seen.insert(d.spec).second) continue;
    const auto* inst = variable_instance(d.spec, point, d.variable_type);
    if (!inst || !sema::no_errors(inst->cell.diags)) continue;
    // The initializer's demands inherit the outer point. Their own source locations are kept
    // for the END worklist and diagnostics in the initializer still refer to its own tokens.
    enqueue(inst->cell.demands, depth + 1);
  }
}

void Program::instantiate_all(u32 first) {
  // [temp.expl.spec]/7: a specialization is explicitly specialized before its first use that
  // would instantiate it: before any earlier cell demanded it, or instantiated the class. A group
  // from `first` checks the specializations from there on; a use before an earlier one is in an
  // earlier group, which checks it (#1704). An instance asks about its own specializations.
  if (first == 0) specializations_before(end());
  else specializations_from(first);
  // The demands of every cell, in item order, then those of each instance as it is made: the END
  // worklist of §B6.2, deterministic.
  std::vector<sema::Demand> work;
  // What a body requires, besides what its cell demanded: every member function of a class
  // template specialization it names, a constructor or destructor it runs included
  // ([temp.inst]/4), found by walking its tree. A synthesized member emitted only on use is walked
  // where something uses it.
  std::map<EntityId, std::size_t> unused_synthesized;
  std::set<EntityId> used_special_members;
  std::set<EntityId> tables;
  std::vector<std::size_t> promoted_initializers;
  std::function<void(std::span<const EntityId>, ItemId)> require;
  auto required_members = [&](NodeId root, ItemId at) {
    std::vector<EntityId> refs;
    references(root, refs);
    // A constructor can destroy the members it has initialized ([except.ctor]).
    if (root != NodeId::none && w_->ins.ast.is<ast::Compound>(root))
      for (ast::Child c : w_->ins.ast.children(w_->ins.ast.get<ast::Compound>(root).stmts))
        if (w_->ins.ast.is<ast::MemberInit>(c.id))
          if (const EntityId d = classes_.destructor_of(w_->ins.ast.get<ast::MemberInit>(c.id).type); d != EntityId::none)
            refs.push_back(d);
    require(refs, at);
  };
  // A dynamic class's table names the definitions in its slots: emitting a constructor or a
  // destructor that installs it requires those of its class template specializations ([temp.inst]).
  auto require_table = [&](EntityId cls, ItemId at) {
    const auto* owner = classes_.find(cls);
    if (!owner || !owner->dynamic || !tables.insert(cls).second) return;
    std::vector<EntityId> slots;
    for (const sema::VirtualSlot& slot : owner->dynamic->slots)
      if (!slot.pure) slots.push_back(slot.function);
    for (const sema::GroupTable& table : owner->dynamic->group)
      for (const sema::VirtualSlot& slot : table.slots)
        if (!slot.pure) slots.push_back(slot.function);
    require(slots, at);
  };
  auto special_member = [&](EntityId e) {
    const auto kind = w_->entities.rec(e).kind;
    return kind == sema::EntityKind::constructor || kind == sema::EntityKind::destructor;
  };
  auto require_installed = [&](EntityId f, ItemId at) {
    if (special_member(f)) require_table(w_->entities.rec(f).scope, at);
  };
  auto walk_one = [&](std::size_t i) {
    require_installed(synth_[i].decl.entity, id(synth_[i].item));
    const auto [body, closures] = [&] {
      const ast::BodySema& b = synthesized_body(i);
      return std::pair(b.tree, b.closures);
    }();
    if (const auto result = synth_results_.find(i); result != synth_results_.end()) {
      for (const engine::Diagnostic& d : result->second.second)
        if (!std::ranges::contains(end_diags_, d)) end_diags_.push_back(d);
      work.insert(work.end(), result->second.first.begin(), result->second.first.end());
    }
    const ItemId at = id(synth_[i].item);
    required_members(body, at);
    // The lambdas of default member initializers that a constructor runs.
    for (const auto& closure : w_->ins.seqs.elements(closures)) {
      if (!sema::Sema::closure_has_code(*w_, closure)) continue;
      required_members(closure.body, at);
      required_members(closure.invoker_body, at);
    }
  };
  require = [&](std::span<const EntityId> refs, ItemId at) {
    for (EntityId e : refs) {
      // The definition of a nontrivial defaulted destructor that something uses.
      if (auto destructor = defaulted_destructors_.extract(e); !destructor.empty()) synth_.push_back(destructor.mapped());
      if (const auto unused = unused_synthesized.extract(e); !unused.empty()) walk_one(unused.mapped());
      if (may_have_virtual_layouts_ && special_member(e)) used_special_members.insert(e);
      if (auto assign = copy_assignments_.find(e); assign != copy_assignments_.end() && assign->second.body &&
          !assign->second.emitted) {
        assign->second.emitted = true;
        synth_.push_back(assign->second.definition);
        work.insert(work.end(), assign->second.demands.begin(), assign->second.demands.end());
      }
      if (auto constructor = defaulted_constructors_.find(e);
          constructor != defaulted_constructors_.end() && !constructor->second.emitted) {
        constructor->second.emitted = true;
        const auto& body = defaulted_constructor_body(constructor->second);
        // A default member initializer that is ill-formed or that ycxx does not support.
        for (const engine::Diagnostic& d : body.diags)
          if (!std::ranges::contains(end_diags_, d)) end_diags_.push_back(d);
        synth_bodies_.emplace(synth_.size(), body.value);
        synth_.push_back(constructor->second.definition);
        work.insert(work.end(), body.demands.begin(), body.demands.end());
      }
      if (auto equality = implicit_equalities_.find(e); equality != implicit_equalities_.end() &&
          equality->second.body && !equality->second.emitted) {
        equality->second.emitted = true;
        synth_bodies_.emplace(synth_.size(), *equality->second.body);
        synth_.push_back(equality->second.definition);
        work.insert(work.end(), equality->second.demands.begin(), equality->second.demands.end());
      }
      if (auto move = move_constructors_.extract(e); !move.empty()) {
        auto& pending = move.mapped();
        synth_bodies_.emplace(synth_.size(), pending.body);
        synth_.push_back(pending.definition);
        work.insert(work.end(), pending.demands.begin(), pending.demands.end());
      }
      if (const auto i = member_initializer_index(e); i && member_initializers_[*i].type_only) {
        member_initializers_[*i].type_only = false;
        // This initializer was already evaluated. Emitting its storage has no new semantic point.
        retain_member(e);
        promoted_initializers.push_back(*i);
      }
      // A closure's callable address can survive folding even when its owner's storage does not.
      if (const auto c = declaration_closures_.find(std::to_underlying(e));
          c != declaration_closures_.end() && c->second.lazy_member != EntityId::none)
        if (const auto i = member_initializer_index(c->second.lazy_member); i && !member_initializers_[*i].emits_closures()) {
          member_initializers_[*i].native_closure_use = true;
          promoted_initializers.push_back(*i);
        }
      if (!defaulted_special_member(e) &&
          (member_patterns_.contains(std::to_underlying(e)) || !emits_instance(e)))
        work.push_back({e, ast::Loc{at, 0}});
    }
  };
  const auto required_part = [&](NodeId root, ast::SeqId<ast::ClosureDef> closures, ItemId at, u32 part_offset = 0) {
    std::vector<EntityId> refs;
    part_references(root, closures, refs);
    const auto first = work.size();
    require(refs, at);
    if (root == NodeId::none || first == work.size()) return;

    // The committed AST already requires these definitions. Keep their written constructor
    // sites as evidence without changing the worklist or the semantic point of instantiation.
    const auto from_part = [&](const sema::Demand& d) {
      return d.at == ast::Loc{at, 0} && !d.call && !d.variable_type &&
             member_patterns_.contains(std::to_underlying(d.spec)) &&
             w_->entities.rec(d.spec).kind == sema::EntityKind::constructor;
    };
    auto new_demands = std::span(work).subspan(first);
    std::map<EntityId, std::optional<engine::DiagnosticRange>> constructors;
    for (const auto& demand : new_demands)
      if (from_part(demand)) constructors.try_emplace(demand.spec);
    if (constructors.empty()) return;

    const auto record_calls = [&](this const auto& self, const ast::Red& node) -> void {
      // An argument or member initializer replayed from another declaration has its own source.
      if (node.is<ast::ConstantProbe>() || node.is<ast::DefaultArg>() || node.is<ast::DefaultMemberInit>()) return;
      if (node.is<ast::CtorCall>() && node.width()) {
        if (auto site = constructors.find(node.get<ast::CtorCall>().ctor); site != constructors.end() && !site->second)
          site->second = engine::DiagnosticRange{{std::to_underlying(at), node.offset()}, node.width()};
      }
      node.for_each_child(self);
    };
    record_calls(ast::Red(w_->ins.ast, root, part_offset));
    for (auto& demand : new_demands) {
      if (!from_part(demand)) continue;
      if (const auto site = constructors.find(demand.spec); site != constructors.end()) demand.call = site->second;
    }
  };
  auto require_value = [&](ConstId value, ItemId at) {
    if (value == ConstId::none) return;
    std::vector<EntityId> refs;
    references(value, refs);
    require(refs, at);
  };
  // A constant initializer can name a function in the emitted data instead of in a body.
  auto require_static_values = [&](const ast::ItemSema& part, ItemId at) {
    if (part.tree == NodeId::none || !w_->ins.ast.is<ast::DeclGroup>(part.tree)) return;
    for (const ast::Child child : w_->ins.ast.children(w_->ins.ast.get<ast::DeclGroup>(part.tree).declarators)) {
      const auto declarator = w_->ins.ast.get<ast::Declarator>(child.id);
      if (declarator.value == ConstId::none) continue;
      const auto declaration = w_->ins.seqs.at(part.decls, declarator.decl);
      if (declaration.kind == ast::DeclKind::variable && (declaration.flags & sema::decl_flag::definition))
        require_value(declarator.value, at);
    }
  };
  // The items with cells, in item order: a group's Program has few (#947).
  std::set<u32> analysed;
  item_cells_.add_items(analysed);
  class_cells_.add_items(analysed);
  body_cells_.add_items(analysed);
  for (u32 k : analysed) {
    if (item_cells_[k]) {
      work.insert(work.end(), item_cells_[k]->demands.begin(), item_cells_[k]->demands.end());
      // A namespace-scope variable's initializer, and its destructor ([basic.start.term]), are code
      // of the unit's initialization function.
      if (!templated_body(k) && in_class_[k]) {
        const auto& part = item_cells_[k]->value;
        required_part(NodeId::none, part.closures, id(k));
        require_static_values(part, id(k));
      }
      if (!templated_body(k) && !in_class_[k]) {
        const auto& part = item_cells_[k]->value;
        required_part(part.tree, part.closures, id(k));
        for (const ast::DeclSema& d : w_->ins.seqs.elements(item_cells_[k]->value.decls))
          if (d.kind == ast::DeclKind::variable && d.entity != EntityId::none && (d.flags & sema::decl_flag::definition)) {
            QualType t = d.type;
            while (w_->types.is_array(t)) t = w_->types.rec(t).inner;
            EntityId dtor = w_->types.is_class(t) ? classes_.destructor_of(t) : EntityId::none;
            if (dtor != EntityId::none) require(std::array{dtor}, id(k));
          }
      }
    }
    if (class_cells_[k])
      work.insert(work.end(), class_cells_[k]->demands.begin(), class_cells_[k]->demands.end());
    if (body_cells_[k]) {
      work.insert(work.end(), body_cells_[k]->demands.begin(), body_cells_[k]->demands.end());
      const auto& part = body_cells_[k]->value;
      if (!templated_body(k)) {
        required_part(part.tree, part.closures, id(k), items_->items[k].decl_length());
        if (w_->ins.seqs.size(item_cells_[k]->value.decls) > 0)
          if (const EntityId f = w_->ins.seqs.at(item_cells_[k]->value.decls, 0).entity; f != EntityId::none)
            require_installed(f, id(k));
      }
    }
  }
  // A key function defined here owns its class's table (Itanium C++ ABI §5.2.3).
  const auto classes = classes_.classes();
  for (EntityId c : std::vector<EntityId>(classes.begin(), classes.end())) {
    const auto& record = classes_.rec(c);
    if (!record.dynamic || record.dynamic->key_function == EntityId::none ||
        !function_defined_before(record.dynamic->key_function, end())) continue;
    if (const auto at = member_decl(record.dynamic->key_function)) require_table(c, at->item);
  }
  for (const auto& [e, k] : explicit_specs_) {
    const auto& entity = w_->entities.rec(EntityId(e));
    if (entity.kind == sema::EntityKind::destructor && compatibility() == ast::Compatibility::clang)
      continue;
    // Instantiated in a constant evaluation before it: an instance exists, since none is made
    // once the explicit specialization precedes the point.
    auto c = class_points_.find(e);
    bool used = (c != class_points_.end() && c->second < k) || instance_index_.contains(e) || var_index_.contains(e);
    auto demanded = [&](const auto& cell) {
      return cell && std::ranges::any_of(cell->demands, [&](const sema::Demand& d) { return std::to_underlying(d.spec) == e; });
    };
    for (u32 j = 0; j < k && !used; ++j)
      used = demanded(item_cells_[j]) || demanded(class_cells_[j]) || demanded(body_cells_[j]);
    if (!used) {
      used = std::ranges::any_of(class_member_order_, [&](const auto& key) {
        const auto& cell = class_member_cells_.at(key);
        return class_points_.at(key.second) < k && sema::no_errors(cell.diags) &&
               std::ranges::any_of(cell.demands, [&](const sema::Demand& d) { return std::to_underlying(d.spec) == e; });
      });
    }
    // Cleanup references in ordinary bodies and variable definitions are first collected above.
    // A template body added later to the worklist can be instantiated after its source item.
    if (!used && entity.kind == sema::EntityKind::destructor)
      used = std::ranges::any_of(work, [&](const sema::Demand& demand) {
        return std::to_underlying(demand.spec) == e && index(demand.at.item) < k;
      });
    if (!used) continue;
    ast::NameId name = entity.name;
    auto at = spec_names_.find(e);
    end_diags_.push_back({engine::Loc{std::to_underlying(id(k)), at == spec_names_.end() ? 0 : at->second},
                          sema::diag_id(sema::Diag::specialized_after_use),
                          {{std::to_underlying(name), w_->ins.names.fp(name)}}});
  }
  // The synthesized special members' bodies, those of classes instantiated as the worklist runs
  // included.
  std::size_t walked = 0;
  auto walk_synthesized = [&] {
    for (; walked < synth_.size(); ++walked) {
      EntityId cls = synthesized_class(synth_[walked]);
      if (w_->types.is_dependent(w_->types.class_type(cls))) continue;
      const EntityId member = synth_[walked].decl.entity;
      if (emitted_on_use(member) && !used_special_members.contains(member)) unused_synthesized.emplace(member, walked);
      else walk_one(walked);
    }
  };
  walk_synthesized();
  std::vector<u32> depth(work.size(), 1);
  // Only explicit demands inherit a parent. AST and synthesized references appended by
  // required_part, walk_synthesized, and promotions may have no written call.
  std::vector<std::optional<std::size_t>> parent;
  const auto deduction_call = [](const Instance& cause, const engine::Diagnostic& diagnostic) {
    return sema::Demand{cause.spec, {ItemId(diagnostic.at.item), diagnostic.at.offset}, std::nullopt, diagnostic.range};
  };
  const auto position = [&](engine::Loc loc) { return std::pair(index(ItemId(loc.item)), loc.offset); };
  std::set<EntityId> deduction_sites;
  auto attach_instantiation = [&](const Instance& instance, std::vector<sema::Demand> chain, bool deduced_root) {
    if (instance.body.diags.empty()) return;
    auto note = [&](const sema::Demand& demand) {
      const auto& entity = w_->entities.rec(demand.spec);
      ast::Builder builder(w_->ins, &arena_);
      AtItem questions(*this, index(demand.at.item), false);
      std::vector<engine::Diagnostic> unused;
      sema::Sema spelling(*w_, builder, questions, unused, demand.at.item, 0);
      std::string pretty;
      if (spelling.append_pretty_name(pretty, demand.spec, true)) {
        if (pretty.starts_with("::")) pretty.erase(0, 2);
      } else {
        pretty = w_->ins.names.spelling(entity.name);
      }
      const auto name = w_->ins.names.intern(pretty);
      return engine::DiagnosticNote{demand.call, sema::diag_id(Diag::instantiated_here),
                                    {{std::to_underlying(name), w_->ins.names.fp(name)}}};
    };
    std::set<EntityId> visited;
    const auto attach = [&](this const auto& self, const Instance& failed, bool from_deduction) -> void {
      if (!visited.insert(failed.spec).second) return;
      const bool direct = chain.back().call.has_value();
      const auto specialization = w_->ins.entities.fp(failed.spec);
      const auto existing = instantiation_sites_.find(failed.spec);
      bool replace = existing == instantiation_sites_.end() || (direct && !has_direct_instantiation_site(specialization));
      if (!replace && direct && (from_deduction || deduction_sites.contains(failed.spec))) {
        // Deduction-only calls are visited separately from explicit demands. Choose the site as
        // if both were seen in written order, with the outermost written call deciding.
        const auto outer = std::ranges::find_if(chain, [](const auto& demand) { return demand.call.has_value(); });
        replace = position(outer->call->first) < position(existing->second.back().range->first);
      }
      if (replace) {
        std::vector<engine::DiagnosticNote> notes;
        constexpr std::size_t inner_limit = 4;
        std::size_t count = 0;
        const sema::Demand* outermost = nullptr;
        for (const auto& demand : std::views::reverse(chain)) {
          if (!demand.call) continue;
          if (++count <= inner_limit) notes.push_back(note(demand));
          outermost = &demand;
        }
        if (count > inner_limit) {
          if (count > inner_limit + 1)
            notes.push_back({{}, sema::diag_id(Diag::instantiation_sites_omitted),
                             {engine::diag_arg(count - inner_limit - 1)}});
          notes.push_back(note(*outermost));
        }
        if (!notes.empty()) {
          instantiation_sites_.insert_or_assign(failed.spec, std::move(notes));
          // A direct written demand can replace earlier notes that only named an ancestor.
          if (direct) direct_instantiation_sites_.insert(specialization);
          if (from_deduction) deduction_sites.insert(failed.spec);
          else deduction_sites.erase(failed.spec);
        }
      }

      // Deduction has already analyzed the cause. Follow its written call for the report;
      // other demands in a rejected body still do not enter the worklist.
      for (const auto& diagnostic : failed.body.diags) {
        const auto* target = return_deduction_failure(diagnostic);
        if (!target) continue;
        chain.push_back(deduction_call(*target, diagnostic));
        self(*target, true);
        chain.pop_back();
      }
    };
    attach(instance, deduced_root);
  };
  auto record_instantiation = [&](std::size_t i, const Instance& instance) {
    if (instance.body.diags.empty()) return;
    std::vector<sema::Demand> chain;
    for (std::optional<std::size_t> at = i; at; at = parent[*at]) chain.push_back(work[*at]);
    std::ranges::reverse(chain);
    attach_instantiation(instance, std::move(chain), false);
  };
  const u32 limit = instantiation_limit;
  std::set<u32> seen;
  std::size_t walked_members = 0;
  std::size_t walked_initializers = 0;
  std::size_t walked_promotions = 0;
  std::size_t walked_member_values = 0;
  std::size_t walked_instances = 0;
  std::size_t walked_variable_values = 0;
  std::size_t walked_replayed_closures = 0;
  std::set<EntityId> included_initializers;
  auto require_initializer = [&](const MemberInitializer& initializer) {
    if (!included_initializers.insert(initializer.member).second) return;
    work.append_range(initializer.demands);
    required_part(NodeId::none, initializer.closures, id(initializer.item));
  };
  for (std::size_t i = 0; ; ++i) {
    // To a fixed point: a closure's body can need a synthesized member, whose body can instantiate
    // a class with closures of its own.
    do {
      for (; walked_initializers < member_initializers_.size(); ++walked_initializers) {
        const auto& initializer = member_initializers_[walked_initializers];
        if (initializer.emits_closures() && w_->ins.seqs.size(initializer.closures) != 0)
          require_initializer(initializer);
      }
      for (; walked_replayed_closures < replayed_closures_.size(); ++walked_replayed_closures)
        required_part(NodeId::none, replayed_closures_[walked_replayed_closures].closures, id(replayed_closures_[walked_replayed_closures].item));
      depth.resize(work.size(), 1);
      // Class-specialization replay can add member cells while processing this worklist.
      for (; walked_members < class_member_order_.size(); ++walked_members) {
        const auto key = class_member_order_[walked_members];
        const auto& cell = class_member_cells_.at(key);
        if (!sema::no_errors(cell.diags)) continue;
        const auto& part = cell.value;
        required_part(NodeId::none, part.closures, id(key.first));
        require_static_values(part, id(key.first));
        depth.resize(work.size(), 1);
        for (sema::Demand demand : cell.demands) {
          if (!demand.variable_type) continue;
          const auto point = class_points_.at(key.second);
          if (point < end()) demand.at = ast::Loc{id(point), 0};
          work.push_back(demand);
          depth.push_back(1);
        }
      }
      // A class static can retain a function address after replaying the initializer
      // separately from its declaration.
      for (; walked_member_values < used_members_.size(); ++walked_member_values) {
        const EntityId member = used_members_[walked_member_values];
        const auto initializer = member_initializer_index(member);
        if (!initializer || member_initializers_[*initializer].type_only) continue;
        const auto& m = member_initializers_[*initializer];
        require_initializer(m);
        require_value(member_init(member), id(m.item));
      }
      for (; walked_promotions < promoted_initializers.size(); ++walked_promotions) {
        const auto& initializer = member_initializers_[promoted_initializers[walked_promotions]];
        require_initializer(initializer);
        if (!initializer.type_only) require_value(member_init(initializer.member), id(initializer.item));
      }
      depth.resize(work.size(), 1);
      if (i == work.size() && (has_type_only_instances() || !pattern_probe_instances_.empty())) {
        // Other checked instances still follow the ordinary emission rules. Walk their
        // definitions if they can promote an instance checked during deduction or a probe.
        for (; walked_instances < instance_order_.size(); ++walked_instances) {
          const Instance& in = *instance_order_[walked_instances];
          if (emits_instance(in.spec) && !seen.contains(std::to_underlying(in.spec)))
            work.push_back({in.spec, {id(in.item), 0}});
        }
        for (; walked_variable_values < var_instances_.size(); ++walked_variable_values) {
          const VarInstance& v = var_instances_[walked_variable_values];
          if (emits_instance(v.spec) && !seen.contains(std::to_underlying(v.spec)))
            work.push_back({v.spec, {id(v.item), 0}});
        }
        depth.resize(work.size(), 1);
      }
      walk_synthesized();
      depth.resize(work.size(), 1);
    } while (walked_initializers < member_initializers_.size() || walked_members < class_member_order_.size() ||
             walked_member_values < used_members_.size() || walked_promotions < promoted_initializers.size());
    if (i == work.size()) break;
    parent.resize(work.size());
    if (!seen.insert(std::to_underlying(work[i].spec)).second) {
      if (const auto prior = instance_index_.find(std::to_underlying(work[i].spec)); prior != instance_index_.end())
        record_instantiation(i, instances_[prior->second]);
      continue;
    }
    type_only_instances_.erase(work[i].spec);
    pattern_probe_instances_.erase(work[i].spec);
    required_.push_back(work[i].spec);
    if (depth[i] > limit) {
      if (!depth_reported_)
        end_diags_.push_back({engine::Loc{std::to_underlying(work[i].at.item), work[i].at.offset},
                              sema::diag_id(sema::Diag::instantiation_depth), {engine::diag_arg(limit)}});
      depth_reported_ = true;
      break;
    }
    // A variable template specialization's initializer, and what it demands ([temp.inst]/7).
    end_at_ = engine::Loc{std::to_underlying(work[i].at.item), work[i].at.offset};
    if (const VarInstance* v = variable_instance(work[i].spec, end())) {
      if (sema::no_errors(v->cell.diags)) {
        work.append_range(v->cell.demands);
        parent.resize(work.size(), i);
        required_part(NodeId::none, v->cell.value.closures, id(v->item));
        require_static_values(v->cell.value, id(v->item));
        walk_synthesized();
        depth.resize(work.size(), depth[i] + 1);
      }
      continue;
    }
    const Instance* in = instance(work[i].spec, end());
    if (!in) continue;
    record_instantiation(i, *in);
    if (in->failed || !sema::no_errors(in->body.diags)) continue;  // what an erroneous instance demands is not code
    for (const sema::Demand& d : in->body.demands) {
      work.push_back(d);
      parent.push_back(i);
      depth.push_back(depth[i] + 1);
    }
    required_part(in->body.value.tree, in->body.value.closures, id(in->item), items_->items[in->item].decl_length());
    require_installed(in->spec, id(in->item));
    walk_synthesized();
    depth.resize(work.size(), depth[i] + 1);
  }
  check_type_only_instances(seen);
  // Calling an ordinary member of a class specialization can require deduction without
  // adding a function-template demand. Its diagnostic still has the written call site.
  const auto record_deduction_calls = [&](const auto& cell) {
    if (!cell) return;
    for (const auto& diagnostic : cell->diags) {
      const auto* target = return_deduction_failure(diagnostic);
      if (target && diagnostic.range)
        attach_instantiation(*target, {deduction_call(*target, diagnostic)}, true);
    }
  };
  for (u32 k : analysed) {
    if (k < first) continue;
    record_deduction_calls(item_cells_[k]);
    record_deduction_calls(class_cells_[k]);
    record_deduction_calls(body_cells_[k]);
  }
}

void Program::mark_type_only_instances(std::size_t first_function, std::size_t first_variable, std::size_t first_member) {
  for (const Instance* in : std::span(instance_order_).subspan(first_function))
    type_only_instances_.insert(in->spec);
  for (std::size_t v = first_variable; v < var_instances_.size(); ++v)
    type_only_instances_.insert(var_instances_[v].spec);
  for (std::size_t m = first_member; m < member_initializers_.size(); ++m)
    member_initializers_[m].type_only = true;
}

// Expressions in an instantiated body have their own evaluation contexts. Check the
// definitions they require, including a called member with a written return type.
// The checked definitions have no native roots of their own ([dcl.spec.auto.general], [temp.inst]).
void Program::check_type_only_instances(const std::set<u32>& native) {
  if (!has_type_only_instances()) return;
  struct Pending {
    sema::Demand demand;
    u32 depth;
  };
  std::vector<Pending> work;
  std::set<EntityId> checked;
  std::size_t walked_functions = 0;
  std::size_t walked_variables = 0;
  std::size_t walked_members = 0;
  for (std::size_t i = 0; ; ++i) {
    // A pattern's immediate-status probe alone has no demand for the body's callees.
    for (; walked_functions < instance_order_.size(); ++walked_functions) {
      const Instance& in = *instance_order_[walked_functions];
      if (type_only_instances_.contains(in.spec)) work.push_back({{in.spec, {id(in.item), 0}}, 1});
    }
    for (; walked_variables < var_instances_.size(); ++walked_variables) {
      const VarInstance& v = var_instances_[walked_variables];
      if (type_only_instances_.contains(v.spec)) work.push_back({{v.spec, {id(v.item), 0}}, 1});
    }
    for (; walked_members < member_initializers_.size(); ++walked_members) {
      const auto& initializer = member_initializers_[walked_members];
      if (initializer.type_only) work.push_back({{initializer.member, {id(initializer.item), 0}}, 1});
    }
    if (i == work.size()) break;
    const auto [d, depth] = work[i];
    if (native.contains(std::to_underlying(d.spec)) || !checked.insert(d.spec).second) continue;
    end_at_ = engine::Loc{std::to_underlying(d.at.item), d.at.offset};
    if (too_deep(depth - 1, index(d.at.item), d.at.offset)) break;
    const std::size_t first_fn = instance_order_.size();
    const std::size_t first_var = var_instances_.size();
    const std::size_t first_member = member_initializers_.size();
    auto enqueue = [&](std::span<const sema::Demand> demands, NodeId tree, ast::SeqId<ast::ClosureDef> closures,
                       u32 item, ConstId value = ConstId::none) {
      for (const auto& next : demands) work.push_back({next, depth + 1});
      std::vector<EntityId> refs;
      part_references(tree, closures, refs);
      references(value, refs);
      for (EntityId ref : refs)
        if (member_patterns_.contains(std::to_underlying(ref))) work.push_back({{ref, {id(item), 0}}, depth + 1});
    };
    if (const auto m = member_initializer_index(d.spec)) {
      const auto& initializer = member_initializers_[*m];
      enqueue(initializer.demands, NodeId::none, initializer.closures, initializer.item, member_init(d.spec));
    } else if (const VarInstance* v = variable_instance(d.spec, end())) {
      if (sema::no_errors(v->cell.diags)) enqueue(v->cell.demands, v->cell.value.tree, v->cell.value.closures, v->item);
    } else if (const Instance* in = instance(d.spec, end())) {
      if (!in->failed && sema::no_errors(in->body.diags))
        enqueue(in->body.demands, in->body.value.tree, in->body.value.closures, in->item);
    }
    mark_type_only_instances(first_fn, first_var, first_member);
  }
}

void Program::attach_constant_body(interp::Callee& callee, const irgen::FunctionIr& ir) {
  callee.body = &ir.body;
  callee.locations = ir.debug.loc;
}

interp::Callee Program::function_ir(EntityId f, u32 item, bool* diagnosed_failure) {
  if (sema::Sema::closure_member(*w_, f)) return closure_ir(f, item);
  interp::Callee c;
  c.is_constexpr = is_constexpr(f, item);
  const auto& entity = w_->entities.rec(f);
  if (entity.kind == sema::EntityKind::constructor || entity.kind == sema::EntityKind::destructor)
    c.lifetime_class = entity.scope;
  if (auto constructor = dynamic_synthesized_.find(f); constructor != dynamic_synthesized_.end()) {
    if (!c.is_constexpr) return c;
    const std::size_t index = constructor->second;
    const auto& s = synth_[index];
    const u32 key = std::to_underlying(f);
    if (!instance_irs_.contains(key)) {
      const auto& body = synthesized_body(index);
      std::optional<irgen::FunctionIr> ir;
      if (body.tree != NodeId::none) {
        irgen::FunctionInput input{f, s.decl, body, id(s.item), 0};
        input.this_type = this_type(s.decl);
        // L1 constant evaluation runs the checked initialization of the subobjects.
        // Native IR generation separately supplies the constructor's ABI table.
        AtItem q(*this, s.item, true);
        q.own_class_complete = true;
        if (class_patterns_.contains(std::to_underlying(w_->entities.rec(f).scope))) q.at_point = end();
        sema::EvalFacts facts(*w_, q);
        if (auto r = irgen::function_ir(w_->ins, input, facts)) ir = std::move(*r);
      }
      instance_irs_.emplace(key, std::move(ir));
    }
    const auto& ir = instance_irs_.at(key);
    if (!ir) c.unsupported = true;
    else {
      attach_constant_body(c, *ir);
      c.default_constructs = w_->entities.rec(f).scope;
    }
    return c;
  }
  const auto constructor = defaulted_constructors_.find(f);
  const auto equality = implicit_equalities_.find(f);
  if (auto copy = copy_assignments_.find(f); copy != copy_assignments_.end() || constructor != defaulted_constructors_.end() ||
      equality != implicit_equalities_.end()) {
    if (!c.is_constexpr) return c;
    const auto& s = copy != copy_assignments_.end()          ? copy->second.definition
                    : equality != implicit_equalities_.end() ? equality->second.definition
                                                             : constructor->second.definition;
    const auto* body = copy != copy_assignments_.end() ? (copy->second.body ? &*copy->second.body : nullptr)
                       : equality != implicit_equalities_.end()
                           ? (equality->second.body ? &*equality->second.body : nullptr)
                           : &defaulted_constructor_body(constructor->second).value;
    if (!body) return c;
    const u32 key = std::to_underlying(f);
    if (!instance_irs_.contains(key)) {
      std::optional<irgen::FunctionIr> ir;
      if (body->tree != NodeId::none) {
        irgen::FunctionInput input{f, s.decl, *body, id(s.item), 0};
        input.this_type = this_type(s.decl);
        const auto q = synthesis_questions(w_->entities.rec(f).scope, s.item);
        sema::EvalFacts facts(*w_, *q);
        if (auto r = irgen::function_ir(w_->ins, input, facts)) ir = std::move(*r);
      }
      instance_irs_.emplace(key, std::move(ir));
    }
    const auto& ir = instance_irs_.at(key);
    if (!ir) c.unsupported = true;
    else attach_constant_body(c, *ir);
    return c;
  }
  // A specialization needed for constant evaluation uses the same instantiated body as
  // native lowering ([temp.inst]/8).
  const u32 key = std::to_underlying(f);
  const EntityId templ = entity.templ;
  const bool member_instance = member_patterns_.contains(key);
  const bool specialized_destructor = member_instance && entity.kind == sema::EntityKind::destructor &&
                                      explicitly_specialized(f, item);
  const bool class_member = member_instance && !specialized_destructor;
  if (class_member || (templ != EntityId::none && !explicitly_specialized(f, item))) {
    if (!class_member) {
      ensure_declared(templ, item);
      auto def = definitions_.find(std::to_underlying(templ));
      if (def == definitions_.end() || def->second >= item) return c;
    }
    const Instance* in = instance(f, item);
    if (!in || in->item >= item) return c;
    if (in->failed || !sema::no_errors(in->body.diags) || in->body.value.tree == NodeId::none) {
      c.unsupported = true;
      if (diagnosed_failure)
        *diagnosed_failure = !sema::no_errors(in->body.diags) ||
                             (in->failed && body_cells_[in->item] &&
                              !sema::no_errors(body_cells_[in->item]->diags));
      return c;
    }
    if (!instance_irs_.contains(key)) {
      const items::Item& it = items_->items[in->item];
      irgen::FunctionInput input{f, in->decl, in->body.value, id(in->item), it.body_begin - it.begin};
      input.this_type = this_type(in->decl);
      AtInstantiation q(*this, in->item);
      sema::EvalFacts facts(*w_, q);
      std::optional<irgen::FunctionIr> ir;
      if (auto r = irgen::function_ir(w_->ins, input, facts)) ir = std::move(*r);
      instance_irs_.emplace(key, std::move(ir));
    }
    const auto& ir = instance_irs_.at(key);
    if (!ir) c.unsupported = true;
    else attach_constant_body(c, *ir);
    return c;
  }
  ensure_declared(f, item);
  auto def = definitions_.find(std::to_underlying(f));
  if (def == definitions_.end() || declared_at(def->second) > item || (def->second >= item && local_class_item(def->second) == items::none) || !friend_body_ready(def->second) || !member_body_ready(def->second))
    return c;
  if (specialized_destructor && def->second < explicit_specs_.at(key)) return c;
  u32 k = def->second;
  if (!irs_.contains(k)) {
    // A body with errors has no L1: the evaluation stops at the call.
    const Result<ast::BodySema>& body = analyze_body(k);
    std::optional<irgen::FunctionIr> ir;
    const ast::ItemSema& is = item_sema(k).value;
    if (sema::no_errors(body.diags) && body.value.tree != NodeId::none && w_->ins.seqs.size(is.decls) > 0) {
      ast::DeclSema d = completed_declaration(w_->ins.seqs.at(is.decls, 0));
      if (body.value.deduced) d.type = body.value.deduced_type;
      const items::Item& it = items_->items[k];
      irgen::FunctionInput input{d.entity, d, body.value, id(k), it.body_begin - it.begin};
      input.this_type = this_type(d);
      AtItem q(*this, k, true);
      sema::EvalFacts facts(*w_, q);
      if (auto r = irgen::function_ir(w_->ins, input, facts)) ir = std::move(*r);
    }
    irs_.emplace(k, std::move(ir));
  }
  const auto& ir = irs_.at(k);
  if (!ir) {
    c.unsupported = true;
    if (diagnosed_failure && body_cells_[k]) *diagnosed_failure = !sema::no_errors(body_cells_[k]->diags);
  } else attach_constant_body(c, *ir);
  return c;
}

// A closure member's L1 ([expr.prim.lambda.closure]/5: constexpr when it can be), from the body
// that has its lambda: a function defined before `item`, or a specialization instantiated here.
interp::Callee Program::closure_ir(EntityId f, u32 item) {
  interp::Callee r;
  r.is_constexpr = true;
  const u32 key = std::to_underlying(f);
  if (auto it = closure_irs_.find(key); it != closure_irs_.end()) {
    if (!it->second) r.unsupported = true;
    else attach_constant_body(r, *it->second);
    return r;
  }
  // A generic lambda's operator specialized: its instance's body.
  if (auto it = instance_index_.find(key); it != instance_index_.end()) {
    const Instance& in = instances_[it->second];
    if (in.failed) {
      r.unsupported = true;
      return r;
    }
    const items::Item& itm = items_->items[in.item];
    irgen::FunctionInput input{f, in.decl, in.body.value, id(in.item), in.body_offset(itm), false, {}, this_type(in.decl)};
    AtItem q(*this, in.item, !in.part);
    if (in.part && !defining_outer_class(in.item)) q.at_point = end();
    sema::EvalFacts facts(*w_, q);
    std::optional<irgen::FunctionIr> ir;
    if (auto x = irgen::function_ir(w_->ins, input, facts)) ir = std::move(*x);
    auto& slot = closure_irs_[key] = std::move(ir);
    if (!slot) r.unsupported = true;
    else attach_constant_body(r, *slot);
    return r;
  }
  const auto define = [&](const ast::ClosureDef& c, u32 k, u32 begin, bool in_body) {
    if (c.flags & sema::closure_flag::polymorphic_result) {
      r.unsupported = true;
      return r;
    }
    sema::Sema::ClosureMember m =
        sema::Sema::closure_member_def(*w_, c, f, sema::Sema::closure_member_body(c, f), w_->ins.seqs.elements(c.locals));
    irgen::FunctionInput input{f, m.decl, m.body, id(k), begin + c.body_begin, false, {}, m.this_type};
    AtItem q(*this, k, in_body);
    // What it calls may be declared after it, as a template's instantiation may call it
    // ([temp.point]); the evaluation asks whether it is defined.
    if (!in_body && !defining_outer_class(k)) q.at_point = end();
    sema::EvalFacts facts(*w_, q);
    std::optional<irgen::FunctionIr> ir;
    if (auto x = irgen::function_ir(w_->ins, input, facts)) ir = std::move(*x);
    auto& slot = closure_irs_[key] = std::move(ir);
    if (!slot) r.unsupported = true;
    else attach_constant_body(r, *slot);
    return r;
  };
  // A lambda of a declaration part: the part's analysis kept it.
  if (auto it = declaration_closures_.find(key); it != declaration_closures_.end()) {
    const DeclarationClosure& c = it->second;
    if (c.item >= item) return r;
    return define(c.def, c.item, c.begin,
                  (c.def.flags & (sema::closure_flag::generic_invoker | sema::closure_flag::generated_conversion)) != 0);
  }
  // The function whose body has the lambda: past the operators of enclosing lambdas.
  EntityId fn = w_->entities.rec(w_->entities.rec(f).scope).scope;
  while (sema::Sema::closure_member(*w_, fn)) fn = w_->entities.rec(w_->entities.rec(fn).scope).scope;
  if (fn == EntityId::none || w_->entities.rec(fn).kind != sema::EntityKind::function) {
    r.unsupported = true;
    return r;
  }
  const ast::BodySema* body = nullptr;
  u32 k = 0;
  if (const sema::EntityRec& fr = w_->entities.rec(fn); (fr.templ != EntityId::none && !explicitly_specialized(fn, item)) ||
                                                         member_patterns_.contains(std::to_underlying(fn))) {
    const Instance* in = instance(fn, item);
    if (!in || in->failed) return r;
    body = &in->body.value;
    k = in->item;
  } else {
    ensure_declared(fn, item);
    auto def = definitions_.find(std::to_underlying(fn));
    if (def == definitions_.end() || def->second >= item) return r;
    k = def->second;
    body = &analyze_body(k).value;
  }
  for (const ast::ClosureDef& c : w_->ins.seqs.elements(body->closures)) {
    if (c.call != f && c.invoker != f && c.conversion != f) continue;
    const items::Item& it = items_->items[k];
    return define(c, k, it.body_begin - it.begin, true);
  }
  r.unsupported = true;  // its lambda is not in that body: an evaluation cannot go on
  return r;
}

sema::FunctionTypeDeduction Program::generic_instance(EntityId spec, const sema::GenericClosure* known, u32 point) {
  const u32 key = std::to_underlying(spec);
  const sema::EntityRec sr = w_->entities.rec(spec);
  if (auto it = instance_index_.find(key); it != instance_index_.end()) {
    const Instance& in = instances_[it->second];
    if (in.failed || !in.body.value.deduced)
      return {.type = std::nullopt, .diagnosed = true, .diagnosed_instance = !sema::no_errors(in.body.diags)};
    return {in.body.value.deduced_type};
  }
  // Called in its own body: known if its return type is declared, not deduced.
  if (instantiating_.contains(key))
    return {w_->types.has_placeholder(w_->types.rec(sr.type).inner) ? std::nullopt : std::optional(sr.type)};
  EntityId closure = w_->entities.rec(sr.templ).scope;
  EntityId fn = w_->entities.rec(closure).scope;
  // The body that defines the lambda: one being analysed, else a definition before the point or
  // a specialization's instance.
  std::optional<u32> k;
  std::optional<Instantiation> enclosing;
  std::optional<sema::GenericClosure> g;
  if (!known)
    if (auto d = generic_defs_.find(std::to_underlying(sr.templ)); d != generic_defs_.end()) known = &d->second;
  if (known && known->part && known->erroneous) return {std::nullopt, true};  // its definition's errors say it
  if (known && known->part) {  // in a declaration part, analysed or being analysed here
    g = *known;
    k = index(known->part->item);
  } else if (known) {
    g = *known;
    // The body being analysed that has it: its function's, or an enclosing lambda's
    // specialization's, or, past enclosing lambdas' operators, the function's.
    for (EntityId e = fn; !k;) {
      for (auto r = running_bodies_.rbegin(); r != running_bodies_.rend() && !k; ++r)
        if (r->function == e) {
          k = r->item;
          enclosing = r->inst;
        }
      if (k || !sema::Sema::closure_member(*w_, e)) break;
      e = w_->entities.rec(w_->entities.rec(e).scope).scope;
    }
  }
  if (!k) {
    const ast::BodySema* body = nullptr;
    // In a lambda: in the instance of an enclosing generic lambda's operator, or in the body of
    // the function the enclosing lambdas are in.
    if (sema::Sema::closure_member(*w_, fn)) {
      if (auto it = instance_index_.find(std::to_underlying(fn)); it != instance_index_.end()) {
        const Instance& oi = instances_[it->second];
        body = &oi.body.value;
        k = oi.item;
        enclosing = oi.enclosing;
      } else {
        while (sema::Sema::closure_member(*w_, fn)) fn = w_->entities.rec(w_->entities.rec(fn).scope).scope;
      }
    }
    if (body) {
    } else if (const sema::EntityRec& fr = w_->entities.rec(fn); fr.templ != EntityId::none || member_patterns_.contains(std::to_underlying(fn))) {
      const Instance* in = instance(fn, point);
      if (!in || in->failed) return {std::nullopt, in != nullptr};
      k = in->item;
      body = &in->body.value;
      if (fr.templ != EntityId::none) {
        ast::DeclSema t = w_->ins.seqs.at(item_sema(*k).value.decls, 0);
        std::vector<ast::TemplateParamSema> head = w_->ins.seqs.elements(t.template_params);
        enclosing = Instantiation{in->decl, sema::Bindings::of(head.empty() ? 0 : head[0].depth, fr.args)};
      } else {
        enclosing = Instantiation{in->decl, class_args_.at(std::to_underlying(member_patterns_.at(std::to_underlying(fn)).spec))};
      }
    } else {
      ensure_declared(fn, point);
      auto def = definitions_.find(std::to_underlying(fn));
      if (def == definitions_.end() || def->second >= point) return {};
      k = def->second;
      body = &analyze_body(*k).value;
    }
    for (const ast::ClosureDef& c : w_->ins.seqs.elements(body->closures)) {
      if (c.call != sr.templ) continue;
      sema::GenericClosure x;
      x.closure = c.closure;
      x.call = c.call;
      x.call_type = c.call_type;
      x.head = w_->ins.seqs.elements(c.template_params);
      std::vector<ast::LocalRec> locals = w_->ins.seqs.elements(c.locals);
      for (std::size_t i = 0; i < w_->types.rec(c.call_type).params.size() && i < locals.size(); ++i) x.params.push_back(locals[i].name);
      x.body_begin = c.body_begin;
      x.flags = c.flags;
      x.consts = w_->ins.seqs.elements(c.consts);
      x.captures = w_->ins.seqs.elements(c.captures);
      x.pack_extents = w_->ins.seqs.elements(c.pack_extents);
      x.pack_types = w_->ins.seqs.elements(c.pack_types);
      x.pack_fields = w_->ins.seqs.elements(c.pack_fields);
      const std::vector<u32> const_fields = w_->ins.seqs.elements(c.const_fields);
      const std::vector<ConstId> const_field_values = w_->ins.seqs.elements(c.const_field_values);
      for (std::size_t i = 0; i < const_fields.size() && i < const_field_values.size(); ++i)
        x.const_fields.push_back({const_fields[i], const_field_values[i]});
      for (const ast::ExpansionRec& e : w_->ins.seqs.elements(body->expansions)) {
        if (e.begin < c.body_begin || e.begin >= c.end) continue;
        sema::Expansion xe{e.begin, e.end, {}};
        for (const ast::PackRefRec& pr : w_->ins.seqs.elements(e.packs)) xe.packs.push_back({pr.depth, pr.index, pr.fn});
        x.expansions.push_back(std::move(xe));
      }
      x.const_values = w_->ins.seqs.elements(c.const_values);
      x.using_enums = w_->ins.seqs.elements(c.using_enums);
      g = std::move(x);
    }
  }
  if (!k || !g) return {};
  const items::Item& source = items_->items[*k];
  // Reported at the lambda's body, which nests ([temp.inst]/16).
  const u32 part_begin = g->part ? g->part->begin : source.body_begin - source.begin;
  if (too_deep(instantiating_.size(), *k, part_begin + g->body_begin))
    return {std::nullopt, true};
  instantiating_.insert(key);
  Instance in{spec, *k, {}, {}, false, enclosing};
  if (g->part) in.part = part_begin;
  in.body = BodyAnalysis(*this, *k, enclosing, GenericInst{*g, spec, sr.type, sr.args, point}).run();
  if (g->part) declaration_closures(in.body.value.closures, *k, part_begin);
  instantiating_.erase(key);
  in.failed = !sema::no_errors(in.body.diags) || !in.body.value.deduced;
  // Its declaration, as the closure's other members': a member, inline and constexpr when it can be.
  ast::DeclSema d{};
  d.entity = spec;
  d.type = in.body.value.deduced ? in.body.value.deduced_type : sr.type;
  d.kind = ast::DeclKind::function;
  d.linkage = sr.linkage;
  d.flags = sema::u16(sema::decl_flag::member | sema::decl_flag::definition | sema::decl_flag::inline_ |
                      ((g->flags & sema::closure_flag::static_call) ? sema::decl_flag::static_ : 0));
  d.attributes = w_->ins.intern_seq(std::span<const NodeId>{});
  d.constraint = NodeId::none;
  d.constraints = ast::ConstId::none;
  d.contracts = NodeId::none;
  std::vector<ast::ParamSema> params;
  std::vector<ast::LocalRec> locals = w_->ins.seqs.elements(in.body.value.locals);
  for (std::size_t i = 0; i < w_->types.rec(d.type).params.size() && i < locals.size(); ++i)
    params.push_back({EntityId::none, locals[i].type, locals[i].name, NodeId::none, 0});
  d.params = w_->ins.intern_seq(std::span<const ast::ParamSema>(params));
  d.template_params = w_->ins.intern_seq(std::span<const ast::TemplateParamSema>{});
  in.decl = d;
  instance_index_.emplace(key, instances_.size());
  instances_.push_back(std::move(in));
  instance_order_.push_back(&instances_.back());
  const Instance& r = instances_.back();
  if (r.failed) {
    const bool diagnosed = !sema::no_errors(r.body.diags);
    return {.type = std::nullopt, .diagnosed = diagnosed, .diagnosed_instance = diagnosed};
  }
  return {r.body.value.deduced_type};
}

sema::FunctionTypeDeduction Program::deduced_type(EntityId f, u32 item) {
  // A function template specialization's is its instantiation's, instantiated where it is needed
  // ([temp.inst]/8); its template must be defined before the point.
  if (EntityId templ = w_->entities.rec(f).templ; templ != EntityId::none && !explicitly_specialized(f, item)) {
    ensure_declared(templ, item);
    auto def = definitions_.find(std::to_underlying(templ));
    std::optional<u32> defined = def != definitions_.end() ? std::optional(def->second) : std::nullopt;
    // A member template of a class template specialization defined outside the class: the
    // definition of the current instantiation's member template ([temp.mem]/1).
    if (!defined)
      if (auto mt = member_patterns_.find(std::to_underlying(templ)); mt != member_patterns_.end())
        defined = out_of_class_definition(templ, mt->second);
    if (!defined || *defined >= item) return {};
    const Instance* in = instance(f, item);
    if (!in) return {};
    if (in->failed || !in->body.value.deduced) return {std::nullopt, !sema::no_errors(in->body.diags)};
    return {in->body.value.deduced_type};
  }
  // A member function of a class template specialization, instantiated likewise.
  if (member_patterns_.contains(std::to_underlying(f))) {
    const std::size_t first_fn = instance_order_.size();
    const std::size_t first_var = var_instances_.size();
    const std::size_t first_member = member_initializers_.size();
    const Instance* in = instance(f, item);
    if (!in) return {};
    if (in->failed || !in->body.value.deduced) return {std::nullopt, !sema::no_errors(in->body.diags)};
    // Instantiation for deduction alone does not supply a native use. An evaluated
    // reference to this static member will take the ordinary END worklist path.
    constexpr u16 static_member = sema::decl_flag::member | sema::decl_flag::static_;
    if ((in->decl.flags & static_member) == static_member &&
        !(in->decl.flags & (sema::decl_flag::constexpr_ | sema::decl_flag::consteval_)))
      mark_type_only_instances(first_fn, first_var, first_member);
    return {in->body.value.deduced_type};
  }
  ensure_declared(f, item);
  auto def = definitions_.find(std::to_underlying(f));
  if (def == definitions_.end() || declared_at(def->second) > item || (def->second >= item && local_class_item(def->second) == items::none) || !friend_body_ready(def->second) || !member_body_ready(def->second))
    return {};
  const Result<ast::BodySema>& body = analyze_body(def->second);
  if (!body.value.deduced) return {};
  return {body.value.deduced_type};
}

// ---------------------------------------------------------------- one file, for the driver

// Line and column (both from 1) of a byte offset in `text` (ast.md §8.3, step 4).
std::pair<u32, u32> line_column(std::string_view text, u32 offset) {
  u32 line = 1, col = 1;
  for (u32 i = 0; i < offset && i < text.size(); ++i) {
    if (text[i] == '\n') {
      ++line;
      col = 1;
    } else {
      ++col;
    }
  }
  return {line, col};
}

// Preprocesses, splits and analyses one file, and renders every diagnostic as
// `file:line:col: error: message`. Returns the number of errors.
int check_file(std::string_view path, std::string_view text, std::ostream& err) {
  pp::Preprocessed pre = pp::preprocess(text, path);
  items::Items its = items::split(pre.region, ycxx::fingerprint128(path));
  ast::Interners ins;
  sema::World w(ins);
  Program p(w, pre.region, its);
  p.analyze_all();
  struct Line {
    u32 offset;
    lex::Severity severity;
    std::string text;
  };
  std::vector<Line> lines;
  // Phase 4's diagnostics name their file.
  std::vector<pp::Message> pp_messages;
  for (const pp::Diag& d : pre.diags) {
    if (d.file == 0) lines.push_back({d.offset, lex::message_of(d.kind).severity, lex::render(d.kind, d.args)});
    else {
      pp::Session& ps = pp::session();
      std::lock_guard lock(ps.mutex);
      pp_messages.push_back(pp::message(ps, ps.files.id(pre.region.files[d.file]), pre.region.file_names[d.file], d));
    }
  }
  for (const pp::Message& m : pp_messages)
    std::println(err, "{}:{}:{}: {}: {}", m.file, m.line, m.column, m.error ? "error" : "warning", m.text);
  for (const engine::Diagnostic& d : p.diagnostics()) {
    auto kind = sema::sema_diag_of(d.id);
    if (!kind) continue;
    std::vector<u64> args;
    for (const engine::DiagArg& a : d.args) args.push_back(a.raw);
    lines.push_back({p.byte_offset(d.at), sema::message_of(*kind).severity,
                     sema::render(*kind, args, [&](char how, u64 raw) { return p.spell(how, raw); })});
  }
  std::ranges::stable_sort(lines, {}, &Line::offset);
  int errors = static_cast<int>(std::ranges::count_if(pp_messages, &pp::Message::error));
  for (const Line& l : lines) {
    auto [line, col] = line_column(text, l.offset);
    bool error = l.severity == lex::Severity::error;
    errors += error;
    std::println(err, "{}:{}:{}: {}: {}", path, line, col, error ? "error" : "warning", l.text);
  }
  return errors;
}

}  // namespace ycxx::parse
