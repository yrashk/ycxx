// Module implementation unit for ycxx.parse.
// Kept out of parse.cppm so routine edits do not regenerate the ycxx.parse BMI.
module ycxx.parse;

import std;
import ycxx.ast;
import ycxx.engine;
import ycxx.pp;
import ycxx.items;
import ycxx.ir;
import ycxx.irgen;
import ycxx.interp;
import ycxx.sema;
import ycxx.lex;

namespace ycxx::parse {

auto Program::is_complete(EntityId c, u32 item, bool body, bool own) -> bool {
  // A local class is complete past its definition, which its block's analysis completed at its
  // `}` ([class.local]); within it, as any class is.
  if (const auto* entity = w_->entities.find(c); entity && entity->local_class) {
    const auto it = class_items_.find(std::to_underlying(c));
    if (it == class_items_.end() || item < it->second || item > last_member(it->second)) return classes_.is_defined(c);
  }
  // So is a class nested in one, outside the local class ([class.local]/3: also a local class).
  if (const auto it = class_items_.find(std::to_underlying(c)); it != class_items_.end())
    if (const u32 root = local_class_item(it->second); root != items::none && root != it->second &&
                                                       (item < root || item > last_member(root))) {
      if (!classes_.is_defined(c) && std::ranges::find(running_, class_def_key(it->second)) == running_.end())
        class_def(it->second);
      return classes_.is_defined(c);
    }
  // Elsewhere, a local class's item is where the block that defines it is: in a function body, a
  // complete-class context of the classes around it ([class.mem.general]/7).
  {
    const auto def = class_items_.find(std::to_underlying(c));
    for (u32 l = local_class_item(item); l != items::none; l = local_class_item(item)) {
      if (def != class_items_.end() && def->second >= l && def->second <= last_member(l)) break;  // within it
      item = items_->items[l].local_owner;
      body = body || items_->items[item].kind == ItemKind::function;
      own = false;
    }
  }
  // A closure is complete once its class record is published. It has no source declaration
  // to look up, and the variable owning a namespace lambda is still being deduced here.
  if (const auto* entity = w_->entities.find(c);
      entity && entity->kind == sema::EntityKind::class_ && !entity->unnamed_type_ordinal &&
      w_->ins.names.spelling(entity->name).empty())
    return classes_.is_defined(c);
  EntityId templ = w_->entities.rec(c).templ;
  if (templ == EntityId::none &&
      (class_patterns_.contains(std::to_underlying(c)) || out_of_class_member_class(c, item))) {
    const sema::ClassRec* r = instantiate_member_class(c, item);
    return r && r->defined;
  }
  // A member class template's specialization named in a complete-class context of a class that
  // contains the template's class ([class.mem.general]/8): its definition comes before the
  // closing brace, so it is instantiated there, as a nested class is complete there.
  if (templ != EntityId::none && (own || body))
    if (const auto o = class_items_.find(std::to_underlying(w_->entities.rec(templ).scope));
        o != class_items_.end() && o->second >= item && o->second <= last_member(item))
      item = last_member(item);
  ensure_declared(c, item);  // its definition, if an earlier item has it
  if (templ != EntityId::none) specializations_before(c, item);
  auto it = class_items_.find(std::to_underlying(c));
  // A class template specialization is instantiated where it must be complete ([temp.inst]/2),
  // after its template's definition, unless it is explicitly specialized ([temp.expl.spec]).
  if (it == class_items_.end()) {
    // Built-in classes are complete from the start.
    if (templ == EntityId::none && classes_.is_defined(c)) return true;
    if (templ == EntityId::none || explicitly_specialized(c, item)) return false;
    const sema::ClassRec* r = instantiate_class(c, item);
    return r && r->defined;
  }
  u32 d = it->second;
  bool inside = item > d && item <= last_member(d);
  // A class nested in the one being completed was defined before its closing brace; a member
  // body is a complete-class context of every enclosing class ([class.mem.general]/8).
  const bool nested_before_close =
      item < d && (((own || body) && d <= last_member(item)) || (body && within_outer_class(d, item)));
  if ((item < d && !nested_before_close) || (item == d && !own && !body) || (inside && !body)) return false;
  if (classes_.is_defined(c)) return true;
  // Member lookup and classification of defaulted special members can ask during class definition.
  if (std::ranges::find(running_, class_def_key(d)) != running_.end()) return false;
  class_def(d);
  return classes_.is_defined(c);
}

EntityId Program::namespace_lookup_entity(const std::string& path, std::span<const std::string> inline_scopes) {
  const EntityId ordinary = namespace_entity(path);
  if (path.empty() || clang_namespaces_.empty()) return ordinary;
  const EntityId parent = namespace_lookup_entity(parent_of(path), inline_scopes);
  auto entity = w_->entities.rec(ordinary);
  const auto state = clang_namespaces_.find(path);
  const bool both = state != clang_namespaces_.end() &&
      state->second.ordinary != items::none && state->second.inlined != items::none;
  if (!both && entity.scope == parent) return ordinary;
  if (both)
    entity.head = sema::module_namespace_branch(std::ranges::contains(inline_scopes, path));
  entity.scope = parent;
  const EntityId selected = w_->entities.entity(std::move(entity));
  ns_paths_.try_emplace(std::to_underlying(selected), path);
  auto [profile, created] = namespace_lookup_profiles_.try_emplace(selected);
  if (created)
    for (const std::string& scope : inline_scopes)
      if (encloses(scope, path)) profile->second.push_back(scope);
  return selected;
}

EntityId Program::local_namespace_lookup_entity(const std::string& path, u32 item) {
  if (clang_namespaces_.empty()) return namespace_entity(path);
  std::vector<std::string> inline_scopes;
  for (std::string scope = path; !scope.empty(); scope = parent_of(scope))
    if (local_namespace_inline(scope, item)) inline_scopes.push_back(scope);
  return namespace_lookup_entity(path, inline_scopes);
}

auto Program::qualified_decls(std::string_view name, const std::string& ns, u32 item, bool self,
                               LookupNames filter, bool direct_only, bool expression_lookup,
                               EntityId namespace_view) -> std::vector<DeclId> {
  const bool direct_first = filter == LookupNames::immediate_call || filter == LookupNames::qualifiers ||
                            filter == LookupNames::using_declaration;
  auto hiding = filter == LookupNames::immediate_call ? HideTags::functions : HideTags::none;
  if (expression_lookup) hiding = HideTags::ordinary;
  const u32 limit = item + (self ? 1 : 0);
  auto candidates = [&](const std::string& path, EntityId view) {
    if (!direct_first) {
      auto declarations = declared_in(name, path, item, self, /*inhabit=*/false, /*bound_functions=*/false,
                                      hiding, std::nullopt, view);
      filter_lookup(declarations, filter);
      return declarations;
    }
    std::vector<std::string> scopes{path};
    std::vector<DeclId> declarations;
    // [namespace.qual]: only direct members and the inline namespace set precede using-directives.
    for (std::size_t i = 0; i < scopes.size(); ++i) {
      const std::string scope = scopes[i];
      auto own = declared_in(name, scope, item, self, /*inhabit=*/true, /*bound_functions=*/false, hiding, path, view);
      filter_lookup(own, filter);
      declarations.insert(declarations.end(), own.begin(), own.end());
      append_inline_children(scopes, scope, limit);
    }
    return declarations;
  };
  if (!namespace_lookup_profile(namespace_view)) namespace_view = EntityId::none;
  std::vector<DeclId> r = candidates(ns, namespace_view);
  if (!r.empty() || direct_only) return r;
  std::set<std::pair<std::string, EntityId>> visited{{ns, namespace_view}};
  auto follow = [&](auto&& recurse, const std::string& path, EntityId view) -> void {
    auto nominate = [&](const std::string& target, EntityId selected) {
      if (!namespace_lookup_profile(selected)) selected = EntityId::none;
      if (!visited.emplace(target, selected).second) return;
      auto more = candidates(target, selected);
      if (more.empty()) recurse(recurse, target, selected);
      else r.insert(r.end(), more.begin(), more.end());
    };
    std::vector<std::string> scopes{path};
    for (std::size_t i = 0; i < scopes.size(); ++i) {
      const std::string scope = scopes[i];
      for (const Directive& d : directives_) {
        if (d.alias || d.item >= item || d.at != scope) continue;
        if (scope == path && namespace_lookup_profile(view) && local_namespace_lookup_entity(scope, d.item) != view)
          continue;
        if (!d.target) item_sema(d.item);
        if (d.target) nominate(namespace_path(*d.target), *d.target);
      }
      // The fallback searches directives in the entire inline namespace set ([namespace.qual]).
      append_inline_children(scopes, scope, limit);
      if (!direct_first) continue;
      if (auto children = ix_->unnamed_namespaces.find(scope); children != ix_->unnamed_namespaces.end())
        for (const InlineNamespace& child : children->second)
          if (child.item < limit) nominate(child.path, EntityId::none);
    }
  };
  follow(follow, ns, namespace_view);
  return r;
}

auto Program::declared_in(std::string_view name, const std::string& path, u32 item, bool self,
                           bool inhabit, bool bound_functions, HideTags hide_tags,
                           std::optional<std::string_view> inline_from, EntityId namespace_view) -> std::vector<DeclId> {
  std::vector<DeclId> r;
  const u32 limit = item + (self ? 1 : 0);
  const auto lookup_scope = inline_from.value_or(path);
  const bool clang_scope_selection = !clang_namespaces_.empty();
  auto visible_in_enclosing_scope = [&](std::string scope, auto&& namespace_is_inline) {
    while (scope != lookup_scope && !scope.empty() && namespace_is_inline(scope)) scope = parent_of(scope);
    return scope == lookup_scope;
  };
  const auto* requested = namespace_lookup_profile(namespace_view);
  auto matches_view = [&](auto&& namespace_is_inline) {
    if (!requested) return true;
    for (std::string scope(lookup_scope); !scope.empty(); scope = parent_of(scope)) {
      const auto known = clang_namespaces_.find(scope);
      if (known == clang_namespaces_.end() ||
          known->second.ordinary == items::none || known->second.inlined == items::none)
        continue;
      if (std::ranges::contains(*requested, scope) != namespace_is_inline(scope)) return false;
    }
    return true;
  };
  std::vector<std::string> binding_scopes;
  auto add = [&](DeclId declaration, const std::string& ns) {
    r.push_back(declaration);
    if (hide_tags != HideTags::none) binding_scopes.push_back(ns);
  };
  ask(inhabit ? Probe::declared_in_inhabit : Probe::declared_in, name, path);
  // The index's entries that pass the probe, without visiting the name's other declarations: a
  // namespace such as `std` is reopened in each header (#1653).
  const Index::Scoped& scoped = inhabit ? ix_->by_scope : ix_->by_visible_scope;
  const auto entries = scoped.find({name, path});
  auto passing = entries == scoped.end() ? std::span<const std::pair<u32, u32>>{} : std::span(entries->second);
  std::vector<std::pair<u32, u32>> extended;
  if (!inhabit && imported_inline_namespaces_) {
    std::vector<std::string> scopes{path};
    for (std::size_t i = 0; i < scopes.size(); ++i) append_inline_children(scopes, scopes[i], limit);
    if (scopes.size() > 1) {
      extended.append_range(passing);
      // The lexical index has no import edges. A textual extension of an imported inline
      // namespace is indexed under that namespace until lookup follows its imported edge.
      for (const auto& scope : scopes | std::views::drop(1))
        if (const auto child = scoped.find({name, scope}); child != scoped.end())
          extended.append_range(child->second);
      std::ranges::sort(extended);
      extended.erase(std::ranges::unique(extended).begin(), extended.end());
      passing = extended;
    }
  }
  for (auto [j, k] : passing) {
    if (j >= limit) break;
    const items::Item& it = items_->items[j];
    const items::DeclName& n = it.names[k];
    const std::string& ns = name_ns(j, k);
    auto local_inline = [&](const std::string& scope) {
      return local_namespace_inline(scope, j) || (!inhabit && scope.ends_with("(anonymous)"));
    };
    if ((clang_scope_selection && (!inhabit || inline_from) && !visible_in_enclosing_scope(ns, local_inline)) ||
        !matches_view(local_inline))
      continue;
    if (in_class_[j] && !n.member_elaborated_candidate) continue;
    // A typedef declarator after a class's braces is outside the class's lookup prefix,
    // even when its name supplies an unnamed class's linkage spelling ([dcl.typedef]).
    if (it.kind == ItemKind::class_def && (n.flags & items::name_flag::type) &&
        it.begin + n.offset >= it.brace_end && j < item && item <= last_member(j))
      continue;
    if (n.flags & items::name_flag::unknown) {
      if (std::ranges::find(running_, j) != running_.end()) continue;
      item_sema(j);  // resolves its targets
      if (auto t = using_targets_.find({j, n.ordinal}); t != using_targets_.end())
        for (DeclId target : t->second) add(target, ns);
      continue;
    }
    // A scoped enumeration's enumerators are in its own scope ([dcl.enum]/11); the declarators
    // after its braces are not.
    if ((n.flags & (items::name_flag::friend_ | items::name_flag::specialization)) ||
        (it.kind == ItemKind::enum_def && n.ordinal > 0 && !(n.flags & items::name_flag::enumerator) &&
         it.begin + n.offset < it.brace_end))
      continue;
    DeclId id{ids_[j], ast::make_decl_ord(ast::DeclClass::syntactic, n.ordinal)};
    // A C-linkage definition qualified into another namespace does not bind a lexical name.
    // Its earlier declaration is indexed in the target namespace.
    const bool qualified = it.qualifier_begin < it.qualifier_end;
    // A qualified class-head-name defines a member class ([class.pre]/3): it binds no name here.
    if (qualified && it.kind == ItemKind::class_def && n.ordinal == 0 && !it.template_depth && !it.specialization)
      continue;
    const bool requires_confirmation = n.member_elaborated_candidate || n.anonymous_union_candidate;
    auto d = bound_functions || qualified || requires_confirmation ? decl_sema(id) : std::nullopt;
    if (requires_confirmation && (!d || d->entity == EntityId::none)) continue;
    if (qualified) {
      if (auto target = qualified_c_functions_.find({j, n.ordinal});
          target != qualified_c_functions_.end() && target->second != ns)
        continue;
      // [dcl.meaning.general]: a qualified C++ definition binds in its target scope, such as
      // the class of a static data member `O::less` (#1817) or another namespace.
      if (d && d->entity != EntityId::none && !(d->flags & sema::decl_flag::lang_c)) {
        const EntityId scope = w_->entities.rec(d->entity).scope;
        const bool in_class = scope != EntityId::none && w_->entities.rec(scope).kind != sema::EntityKind::namespace_;
        if ((d->flags & sema::decl_flag::member) || in_class || namespace_path(scope) != ns) continue;
      }
    }
    if (bound_functions) {
      // A qualified definition can inhabit this namespace while binding its name elsewhere
      // ([dcl.meaning.general]). Targets of using-declarators were collected above.
      if (!d || d->entity == EntityId::none || d->kind != ast::DeclKind::function ||
          (d->flags & sema::decl_flag::member))
        continue;
      if (!(d->flags & sema::decl_flag::lang_c) && namespace_path(w_->entities.rec(d->entity).scope) != path)
        continue;
    }
    add(id, ns);
  }
  for (const Directive& d : directives_)
    if (d.alias && d.item < limit && d.at == path && w_->ins.names.spelling(*d.alias) == name &&
        matches_view([&](const std::string& scope) { return local_namespace_inline(scope, d.item); }))
      add({ids_[d.item], ast::make_decl_ord(ast::DeclClass::syntactic, 0)}, path);
  for (const SourceImport& source : source_imports_) {
    if (source.item >= limit) break;
    for (u32 i = 0; i < source.exports.size(); ++i) {
      const ModuleExport& entry = source.exports[i];
      if (w_->ins.names.spelling(entry.name) != name ||
          (bound_functions && entry.declaration.kind != ast::DeclKind::function))
        continue;
      auto imported_inline = [&](const std::string& scope) {
        return std::ranges::contains(entry.inline_scopes, scope);
      };
      bool found = entry.scope == path;
      if (clang_scope_selection && (!inhabit || inline_from)) {
        found = (found || !inhabit) && visible_in_enclosing_scope(entry.scope, imported_inline);
      } else if (!inhabit) {
        found = visible_in_enclosing_scope(entry.scope, [&](const std::string& scope) {
          return is_inline_namespace(scope, limit);
        });
      }
      if (found && matches_view(imported_inline))
        add({ids_[source.item], ast::make_decl_ord(ast::DeclClass::injected, i)}, entry.scope);
    }
  }
  if (hide_tags == HideTags::none || r.size() < 2) return r;

  // A name hides a class or enum only within its own binding scope ([basic.lookup.general]).
  // A using-declaration binds in the namespace that introduces it ([namespace.udecl]).
  auto hides_tag = [&](ast::DeclKind kind) {
    return kind == ast::DeclKind::function || (hide_tags == HideTags::ordinary &&
        (kind == ast::DeclKind::variable || kind == ast::DeclKind::data_member || kind == ast::DeclKind::enumerator));
  };
  std::set<std::string_view> hiding_scopes;
  for (std::size_t i = 0; i < r.size(); ++i)
    if (auto d = decl_sema(r[i]); d && hides_tag(d->kind)) hiding_scopes.insert(binding_scopes[i]);
  if (hiding_scopes.empty()) return r;

  std::vector<DeclId> visible;
  for (std::size_t i = 0; i < r.size(); ++i) {
    const auto d = decl_sema(r[i]);
    if (d && (d->kind == ast::DeclKind::class_ || d->kind == ast::DeclKind::enum_) &&
        hiding_scopes.contains(binding_scopes[i]))
      continue;
    visible.push_back(r[i]);
  }
  return visible;
}

auto Program::declared(const ast::DeclSema& d, u32 item, bool replayed_class) -> void {
  decls_[std::to_underlying(d.entity)].push_back({item, d});
  if (d.flags & sema::decl_flag::specialization) explicit_specs_.emplace(std::to_underlying(d.entity), item);
  // A partial specialization ([temp.spec.partial]): a pattern its template's specializations may
  // be instantiated from (`choose_partial`).
  if (d.flags & sema::decl_flag::partial) {
    std::vector<Partial>& ps = partials_[std::to_underlying(w_->entities.rec(d.entity).templ)];
    bool defined = (d.flags & sema::decl_flag::definition) != 0;
    auto p = std::ranges::find(ps, d.entity, &Partial::entity);
    if (p == ps.end()) ps.push_back({item, d.entity, defined});
    else if (defined && !p->defined) *p = {item, d.entity, true};  // its definition, after a declaration
    return;
  }
  if (d.kind == ast::DeclKind::function && (d.flags & sema::decl_flag::definition))
    definitions_[std::to_underlying(d.entity)] = item;
  if (d.kind == ast::DeclKind::class_ && (d.flags & sema::decl_flag::template_)) {
    // A class template's definition: its members are analysed as the current instantiation's
    // (`current_instantiation`), and each specialization from them (`instantiate_class`).
    if (d.flags & sema::decl_flag::definition) class_templates_.emplace(std::to_underlying(d.entity), item);
    return;
  }
  // A variable template's definition: each specialization's initializer is analysed from it
  // (`variable_instance`).
  if (d.kind == ast::DeclKind::variable && (d.flags & sema::decl_flag::template_) && (d.flags & sema::decl_flag::definition))
    var_templates_.emplace(std::to_underlying(d.entity), item);
  if (d.kind == ast::DeclKind::class_ && (d.flags & sema::decl_flag::definition)) {
    if (replayed_class) {
      class_patterns_.emplace(std::to_underlying(d.entity), item);
      return;
    }
    class_items_.emplace(std::to_underlying(d.entity), item);
    class_entities_.emplace(item, d.entity);
    class_heads_.emplace(item, d);
  }
}

auto Program::choose_partial(EntityId spec, u32 point) -> std::optional<Chosen> {
  specializations_before(spec, point);
  const sema::EntityRec rec = w_->entities.rec(spec);
  auto it = partials_.find(std::to_underlying(rec.templ));
  if (it == partials_.end()) return std::nullopt;
  if (too_deep(partial_matching_.size(), it->second.front().item)) return std::nullopt;
  const u32 key = std::to_underlying(spec);
  partial_matching_.insert(key);
  struct Matching {
    std::set<u32>& active;
    u32 key;
    ~Matching() { active.erase(key); }
  } matching{partial_matching_, key};
  // Substitution can instantiate a class and discover more partial specializations.
  const std::vector<Partial> candidates = it->second;
  const auto& primary = w_->entities.rec(rec.templ);
  const EntityId owner = primary.kind == sema::EntityKind::class_template ? primary.scope : EntityId::none;
  sema::Templates t = templates();
  struct Match {
    const Partial* p;
    std::vector<ast::TemplateParamSema> params;
    std::vector<ast::TemplateArg> pattern;
    sema::Bindings args;
    ConstId constraints;
  };
  std::vector<Match> matches;
  for (const Partial& p : candidates) {
    if (p.item >= point) continue;
    const auto member = class_member_cells_.find({p.item, std::to_underlying(owner)});
    const auto& declarations = member == class_member_cells_.end() ? item_sema(p.item) : member->second;
    const ast::DeclSema decl = w_->ins.seqs.at(declarations.value.decls, 0);
    std::vector<ast::TemplateParamSema> params = w_->ins.seqs.elements(decl.template_params);
    std::vector<ast::TemplateArg> pattern = w_->entities.rec(p.entity).args;
    auto a = t.deduce_partial(params, pattern, rec.args);
    if (!a) continue;
    auto args = sema::Bindings::of(params[0].depth, *a);
    if (const auto outer = class_args_.find(std::to_underlying(owner)); outer != class_args_.end())
      for (std::size_t level = 0; level < outer->second.levels.size() && level < args.levels.size(); ++level)
        if (args.levels[level].empty()) args.levels[level] = outer->second.levels[level];
    auto back = substitute_partial_args(p.item, point, params, pattern, args);
    if (!back || !std::ranges::equal(*back, rec.args)) continue;
    // [temp.spec.partial.match]/2: the deduced arguments satisfy its associated constraints.
    // Their mappings are substituted where the specialization is named, so a mapping that names
    // a member (`C<typename rr<T>::type>`) finds it ([temp.constr.normal], [temp.res.general]).
    if (decl.constraints != ConstId::none) {
      auto nf = substitute_constraint_at(decl.constraints, args, point);
      if (!nf || satisfied(*nf, point) != true) continue;
    }
    matches.push_back({&p, std::move(params), std::move(pattern), std::move(args), decl.constraints});
  }
  if (matches.empty()) return std::nullopt;
  auto best = std::ranges::find_if(matches, [&](const Match& m) {
    return std::ranges::all_of(matches, [&](const Match& o) {
      return &m == &o || t.more_specialized_partial(m.params, m.pattern, o.params, o.pattern, m.constraints, o.constraints);
    });
  });
  if (best == matches.end()) return Chosen{matches[0].p->item, {}, true, true};
  return Chosen{best->p->item, std::move(best->args), false, best->p->defined};
}

auto Program::satisfied(ConstId c, u32 point) -> std::optional<bool> {
  if (c == ConstId::none) return true;
  if (w_->ins.values.is<ast::VBoundConstraint>(c)) {
    if (templates().constraint_dependent(c)) return std::nullopt;
    auto resolved = bound_form(c, point, true);
    return resolved ? satisfied(*resolved, point) : std::optional(false);
  }
  if (w_->ins.values.is<ast::VConceptParameter>(c)) {
    auto t = templates();
    if (t.constraint_dependent(c)) return std::nullopt;
    auto resolved = t.substitute_constraint(c, {});
    return resolved ? satisfied(*resolved, point) : std::optional(false);
  }
  if (w_->ins.values.is<ast::VFoldConstraint>(c)) {
    const auto fold = w_->ins.values.get<ast::VFoldConstraint>(c);
    if (w_->ins.seqs.size(fold.packs) == w_->ins.seqs.size(fold.bound))
      return fold_satisfied(c, fold, point);
    if (fold.expression == ConstId::none) return std::nullopt;
    return w_->ins.values.is<ast::VAtom>(fold.expression) ? atom_satisfied(c, point) : satisfied(fold.expression, point);
  }
  if (w_->ins.values.is<ast::VConstraint>(c)) {
    auto v = w_->ins.values.get<ast::VConstraint>(c);
    bool any_unknown = false;
    for (ConstId o : w_->ins.seqs.elements(v.operands)) {
      auto r = satisfied(o, point);
      if (!r) any_unknown = true;
      else if (*r == (v.op == 1)) return *r;  // a false conjunct, a true disjunct
    }
    if (any_unknown) return std::nullopt;
    return v.op == 0;
  }
  return atom_satisfied(c, point);
}

auto Program::substitute_type_at(QualType type, const sema::Bindings& args, u32 point) -> std::optional<QualType> {
  if (end() == 0) return templates().substitute(type, args);
  const u32 item = point < end() ? point : end() - 1;
  AtItem questions(*this, item, false);
  questions.at_point = point;
  std::vector<engine::Diagnostic> diagnostics;
  ast::Builder builder(w_->ins, &arena_);
  sema::Sema sema(*w_, builder, questions, diagnostics, id(item), 0);
  return sema.templates().substitute(type, args);
}

auto Program::bound_form(ConstId c, u32 point, bool satisfaction) -> std::optional<ConstId> {
  auto& forms = satisfaction ? bound_satisfaction_ : bound_comparison_;
  if (const auto saved = forms.find(c); saved != forms.end()) return saved->second;
  const u32 item = end() == 0 ? 0 : point < end() ? point : end() - 1;
  std::optional<ConstId> r;
  if (end() == 0) {
    auto t = templates();
    r = satisfaction ? t.substitute_for_satisfaction(c, {}) : t.substitute_member_constraint(c, {});
  } else {
    AtItem questions(*this, item, false);
    questions.at_point = point;
    std::vector<engine::Diagnostic> diagnostics;
    ast::Builder builder(w_->ins, &arena_);
    sema::Sema sema(*w_, builder, questions, diagnostics, id(item), 0);
    auto t = sema.templates();
    r = satisfaction ? t.substitute_for_satisfaction(c, {}) : t.substitute_member_constraint(c, {});
  }
  forms.insert_or_assign(c, r);
  return r;
}

auto Program::substitute_constraint_at(ConstId c, const sema::Bindings& args, u32 point) -> std::optional<ConstId> {
  if (end() == 0) return templates().substitute_constraint(c, args);
  const u32 item = point < end() ? point : end() - 1;
  AtItem questions(*this, item, false);
  questions.at_point = point;
  std::vector<engine::Diagnostic> diagnostics;
  ast::Builder builder(w_->ins, &arena_);
  sema::Sema sema(*w_, builder, questions, diagnostics, id(item), 0);
  return sema.templates().substitute_constraint(c, args);
}

auto Program::specialization_type(EntityId v, u32 point) -> std::optional<QualType> {
  if (explicitly_specialized(v, point)) {
    auto d = declaration(v, point);
    return d ? std::optional(d->type) : std::nullopt;
  }
  if (partial_matching_.contains(std::to_underlying(v))) return std::nullopt;
  std::optional<Chosen> c = choose_partial(v, point);
  if (c && c->ambiguous) return std::nullopt;
  // A placeholder type is what the specialization's instantiation deduced ([dcl.spec.auto]).
  auto deduced = [&]() -> std::optional<QualType> {
    if (const VarInstance* in = variable_instance(v, point))
      for (const ast::DeclSema& d : w_->ins.seqs.elements(in->cell.value.decls))
        if (d.entity == v) return d.type;
    return std::nullopt;
  };
  if (!c) {
    ensure_declared(w_->entities.rec(v).templ, point);
    auto t = var_templates_.find(std::to_underlying(w_->entities.rec(v).templ));
    if (t != var_templates_.end() && t->second < point && w_->ins.seqs.size(item_sema(t->second).value.decls) > 0 &&
        w_->types.has_placeholder(w_->ins.seqs.at(item_sema(t->second).value.decls, 0).type))
      return deduced();
    return std::nullopt;
  }
  auto t = substitute_type_at(w_->ins.seqs.at(item_sema(c->item).value.decls, 0).type, c->args, point);
  if (t && w_->types.has_placeholder(*t)) return deduced();
  return t;
}

auto AtItem::members_before(u32 cls_item, u32 limit, EntityId owner, ast::NameId name, bool type_only, std::vector<ast::DeclSema>* functions) -> std::optional<ast::DeclSema> {
  std::optional<ast::DeclSema> r;
  std::vector<ast::DeclSema> introduced;  // by earlier using-declarations ([namespace.udecl])
  for (u32 m : p_->items().items[cls_item].members) {
    if (m == limit) break;
    if (!type_only && p_->items().items[m].kind != ItemKind::access_spec &&
        p_->region().tokens[p_->items().items[m].declaration_begin()].kind == lex::Tk::kw_using)
      if (const auto u = p_->member_usings_.find({m, std::to_underlying(owner)}); u != p_->member_usings_.end())
        for (const sema::MemberDeclRec& f : u->second)
          if (f.name == name) introduced.push_back(introduced_declaration(f));
    // An earlier using-declaration's enumerator is a member (#1425); a base's data member is
    // found in the base.
    if (!type_only && p_->items().items[m].kind != ItemKind::access_spec)
      if (const auto u = p_->member_using_values_.find({m, std::to_underlying(owner)}); u != p_->member_using_values_.end())
        for (const Program::UsingValue& v : u->second)
          if (v.name == name && p_->world().entities.rec(v.declaration).kind == sema::EntityKind::enumerator)
            r = introduced_enumerator(v.declaration, p_->world().types.enum_type(p_->world().entities.rec(v.declaration).scope));
    // An earlier using-enum-declaration's enumerators are members ([enum.udecl]/2).
    if (!type_only && p_->items().items[m].kind != ItemKind::access_spec)
      if (const auto u = p_->member_using_enums_.find({m, std::to_underlying(owner)}); u != p_->member_using_enums_.end())
        if (const sema::EnumRec* e = p_->classes_.find_enum(u->second))
          if (const auto value = std::ranges::find(e->enumerators, name, &sema::EnumeratorRec::name); value != e->enumerators.end()) {
            r = introduced_enumerator(value->entity, p_->world().types.enum_type(u->second));
          }
    // In a class template's instantiation, the specialization's own records of its members.
    const ast::ItemSema& ms = p_->class_patterns_.contains(std::to_underlying(owner)) &&
                                    p_->items().items[m].kind != ItemKind::access_spec
                                  ? p_->class_member_sema(m, owner)
                                  : p_->item_sema(m).value;
    for (const ast::DeclSema& d : p_->world().ins.seqs.elements(ms.decls)) {
      // A partial specialization is not found by name lookup ([temp.spec.partial.general]/7).
      if (d.entity == EntityId::none || (d.flags & (sema::decl_flag::friend_ | sema::decl_flag::partial)) ||
          (d.kind == ast::DeclKind::class_ &&
           (owner == EntityId::none || p_->world().entities.rec(d.entity).scope != owner)) ||
          p_->world().entities.rec(d.entity).name != name || p_->scoped_enumerator(d))
        continue;
      const bool type = sema::Sema::is_type(d.kind);
      if (type_only && !type) continue;
      if (functions && d.kind == ast::DeclKind::function) functions->push_back(d);
      // [basic.lookup.general]: a non-type hides a same-scope class or enum name.
      if (!type || !r || sema::Sema::is_type(r->kind)) r = d;
    }
  }
  // An earlier member function with the same parameter-type-list and qualifiers hides one
  // (/11); member function templates are compared by their types alone.
  const auto own_corresponding = [&](const ast::DeclSema& f) {
    return functions && std::ranges::any_of(*functions, [&](const ast::DeclSema& d) {
      return ((d.flags & sema::decl_flag::template_) != 0) == ((f.flags & sema::decl_flag::template_) != 0) &&
             (!(d.flags & sema::decl_flag::template_) || p_->equivalent_heads(d.entity, f.entity)) &&
             d.constraint == NodeId::none && d.constraints == ast::ConstId::none &&
             f.constraint == NodeId::none && f.constraints == ast::ConstId::none &&
             p_->corresponding_signatures(d.type, f.type);
    });
  };
  for (const ast::DeclSema& f : introduced) {
    if (own_corresponding(f)) continue;
    if (!r || sema::Sema::is_type(r->kind)) r = f;
    if (functions) functions->push_back(f);
  }
  return r;
}

auto AtItem::introduced_enumerator(EntityId enumerator, QualType type) -> ast::DeclSema {
  auto& ins = p_->world().ins;
  ast::DeclSema d{};
  d.entity = enumerator;
  d.type = type;
  d.kind = ast::DeclKind::enumerator;
  d.linkage = ast::Linkage::none;
  d.storage = ast::Storage::none;
  d.access = ast::Access::none;
  d.flags = 0;
  d.attributes = ins.intern_seq(std::span<const NodeId>{});
  d.constraint = NodeId::none;
  d.constraints = ast::ConstId::none;
  d.contracts = NodeId::none;
  d.params = ins.intern_seq(std::span<const ast::ParamSema>{});
  d.template_params = ins.intern_seq(std::span<const ast::TemplateParamSema>{});
  return d;
}

auto AtItem::introduced_declaration(const sema::MemberDeclRec& f) -> ast::DeclSema {
  if (f.is_template)
    if (auto t = template_decl(f.entity)) return *t;
  auto& ins = p_->world().ins;
  std::vector<ast::ParamSema> params;
  const sema::TypeRec type = p_->world().types.rec(f.type);
  for (std::size_t i = 0; i < type.params.size(); ++i)
    params.push_back({EntityId::none, type.params[i], ast::NameId{}, i < f.defaults.size() ? f.defaults[i] : NodeId::none, 0});
  ast::DeclSema d{};
  d.entity = f.entity;
  d.type = f.type;
  d.kind = ast::DeclKind::function;
  d.linkage = ast::Linkage::external;
  d.storage = ast::Storage::none;
  d.access = ast::Access::none;
  d.flags = sema::decl_flag::member | (f.is_static ? sema::decl_flag::static_ : 0) |
            (f.is_deleted ? sema::decl_flag::deleted : 0) | (f.is_template ? sema::decl_flag::template_ : 0);
  d.attributes = ins.intern_seq(std::span<const NodeId>{});
  d.constraint = NodeId::none;
  d.constraints = ast::ConstId::none;
  d.contracts = NodeId::none;
  d.params = ins.intern_seq(std::span<const ast::ParamSema>(params));
  d.template_params = ins.intern_seq(std::span<const ast::TemplateParamSema>{});
  d.is_virtual = f.is_virtual;
  d.is_pure = f.is_pure;
  d.explicit_object = f.explicit_object;
  return d;
}

void ItemAnalysis::analyse_module_directive() {
  const auto directive = items::module_directive(p_->region(), it_->declaration_begin());
  const auto& facts = p_->index_facts();
  using Kind = items::ModuleDirectiveKind;
  switch (directive->kind) {
    case Kind::declaration:
      if (it_->parent != items::none)
        s_.diag(0, Diag::module_declaration_position);
      else if (facts.module_declaration != k_)
        s_.diag(0, Diag::module_repeated_declaration);
      else if (facts.global_fragment == items::none && k_ != p_->items().unlogged().top.front())
        s_.diag(0, Diag::module_declaration_position);
      else if (!directive->exported && facts.module_partition.empty()) {
        const auto* source = p_->source_import(k_);
        if (!source)
          s_.diag(0, Diag::module_implicit_import_unsupported, s_.ins().names.intern(directive->name));
        else if (source->namespace_conflict)
          s_.diag(0, Diag::module_namespace_inline_conflict, *source->namespace_conflict);
        else return;
      } else return;
      break;
    case Kind::global_fragment:
      if (facts.global_fragment == k_ && facts.module_declaration != items::none) return;
      s_.diag(0, Diag::module_fragment_position);
      break;
    case Kind::private_fragment:
      s_.diag(0, Diag::module_private_fragment_unsupported);
      break;
    case Kind::import:
      if (directive->exported && !p_->is_module_interface(k_))
        s_.diag(0, Diag::module_export_position);
      else if (it_->parent != items::none || (p_->in_module_purview(k_) && k_ > facts.first_non_import))
        s_.diag(0, Diag::module_import_position);
      else if (directive->name.starts_with(':') && !p_->in_module_purview(k_))
        s_.diag(0, Diag::module_partition_import_position);
      else if (facts.module_partition.empty() && directive->name == p_->module_name(k_))
        s_.diag(0, Diag::module_self_import);
      else if (const auto* source = p_->source_import(k_)) {
        if (source->cyclic)
          s_.diag(0, Diag::module_import_cycle, s_.ins().names.intern(directive->name));
        else if (source->namespace_conflict)
          s_.diag(0, Diag::module_namespace_inline_conflict, *source->namespace_conflict);
        else return;
      } else
        s_.diag(0, Diag::module_import_unsupported, s_.ins().names.intern(directive->name));
      break;
  }
  bad();
}

auto ItemAnalysis::analyse() -> void {
  // A local class its block never defined (an error came first, and said so) declares nothing.
  if (const u32 l = p_->local_class_item(k_); l != items::none && !p_->local_class(l)) return;
  // Keep token offsets relative to the item's written beginning.
  ps_.seek(it_->declaration_begin());
  if (p_->compatibility() == ast::Compatibility::gcc && k_ == p_->index_facts().global_fragment_text)
    s_.diag(0, Diag::module_global_text_gcc);
  bool member = it_->parent != items::none && p_->items().items[it_->parent].kind == ItemKind::class_def;
  const bool anonymous_union = member && p_->items().items[it_->parent].anonymous_union_variable;
  if (anonymous_union && it_->kind != ItemKind::empty && it_->kind != ItemKind::access_spec &&
      (it_->kind != ItemKind::declaration || ps_.is(Tk::kw_using))) {
    s_.diag(ps_.pos(), Diag::anonymous_union_declaration);
    return bad();
  }
  if (it_->kind == ItemKind::module_directive) return analyse_module_directive();
  const bool written_export = ps_.is(Tk::kw_export);
  if (written_export) {
    if (!p_->is_module_interface(k_) || !p_->in_global_scope(k_)) {
      s_.diag(0, Diag::module_export_position);
      return bad();
    }
    if (it_->parent != items::none && p_->exported(it_->parent)) {
      s_.diag(0, Diag::module_export_nested);
      return bad();
    }
    ps_.bump();
  }
  if (p_->is_module_interface(k_) && p_->exported(k_) && (Program::unnamed(p_->ns_of(k_)) ||
      (it_->kind == ItemKind::namespace_def && Program::unnamed(p_->index_facts().inner_of[k_])))) {
    s_.diag(0, Diag::module_export_internal);
    return bad();
  }
  // Classes, enums and templates need module-aware type identities and mangling (#319).
  if (p_->in_module_purview(k_) && !enclosing_linkage() && it_->local_owner == items::none &&
      (it_->kind == ItemKind::class_def || it_->kind == ItemKind::enum_def ||
       (Parser::is_class_key(ps_.kind()) && ps_.kind(1) == Tk::identifier && ps_.kind(2) == Tk::semi) ||
       ps_.is(Tk::kw_enum) || it_->template_depth || it_->specialization || it_->explicit_instantiation)) {
    s_.diag(ps_.pos(), Diag::module_declaration_kind_unsupported);
    return bad();
  }
  switch (it_->kind) {
  case ItemKind::empty: {
    if (!ps_.is(Tk::omp_directive)) break;
    const auto& directive = p_->region().openmp_directives[ps_.tok().payload];
    if (member) {
      s_.diag(0, Diag::openmp_requires_scope);
      break;
    }
    using enum pp::OpenMpRequirementIssue;
    switch (directive.requirement_issue) {
    case none: break;
    case clause: s_.diag(0, Diag::openmp_requires_clause); break;
    case order: s_.diag(0, Diag::openmp_requires_order); break;
    case repeated: s_.diag(0, Diag::openmp_requires_repeated); break;
    case conflict: s_.diag(0, Diag::openmp_requires_conflict); break;
    case late: s_.diag(0, Diag::openmp_requires_late); break;
    }
    break;
  }
  case ItemKind::access_spec: break;
  case ItemKind::stray:  // a `}` that closes nothing ([gram]: no declaration begins with it)
    s_.diag(0, Diag::extraneous_brace);
    bad();
    break;
  case ItemKind::export_block:
  case ItemKind::linkage_block:  // their members are items of their own
    braces_closed();
    break;
  case ItemKind::declaration:
    if (member && class_head_alignment_ahead()) {
      unsupported_class_alignment();
      break;
    }
    if (member && local_member_restricted()) break;
    if (member) member_declaration();
    else declaration();
    if (member && p_->local_class_item(k_) != items::none)
      for (const ast::DeclSema& d : decls_)
        if (d.kind == ast::DeclKind::variable && d.storage == ast::Storage::static_) {
          s_.diag(0, Diag::local_class_static_data_member);  // [class.static.data]
          bad();
          break;
        }
    break;
  case ItemKind::function:
    if (member && local_member_restricted()) break;
    if (member) member_declaration();
    else declaration();
    break;
  case ItemKind::enum_def:
    if (it_->local_owner != items::none && !p_->local_enums_.contains(k_)) break;
    enum_declaration(member ? (inst_ ? inst_->spec : p_->class_entity(it_->parent)) : EntityId::none);
    break;
  case ItemKind::namespace_def: namespace_definition(); break;
  case ItemKind::class_def:
    if (member && it_->unnamed_type_ordinal != items::none) {
      unnamed_nested_class_member();
    } else if (member && p_->named_nested_class(k_)) {
      class_definition();
    } else if (member && p_->member_class_template(k_)) {
          class_definition();  // a member class template ([temp.mem]/1)
    } else if (member) {
      unsupported_token(it_->declaration_begin());  // nested classes
      bad();
    } else {
      class_definition();
    }
    break;
  default:
    unsupported_token(it_->declaration_begin());
    bad();
    break;
  }
  if (!anonymous_union) return;
  // [class.union.anon]/1: each declaration of data members must introduce at least one member.
  // A declaration containing only unnamed bit-fields is accepted in GCC and Clang modes.
  const bool only_padding = s_.compatibility() == ast::Compatibility::spec &&
      p_->unnamed_bit_fields_.contains(k_) &&
      std::ranges::none_of(decls_, [](const ast::DeclSema& decl) { return decl.entity != EntityId::none; });
  // Recovery can reserve a splitter candidate's ordinal without declaring an entity.
  const bool other_member = std::ranges::any_of(decls_, [](const ast::DeclSema& decl) {
    return decl.entity != EntityId::none && decl.kind != ast::DeclKind::data_member;
  });
  if (only_padding || other_member) {
    s_.diag(0, Diag::anonymous_union_declaration);
    bad();
  }
}

auto ItemAnalysis::declaration() -> void {
  const auto enclosing = enclosing_linkage();
  LangLinkage lang = enclosing.value_or(LangLinkage::cxx);
  bool explicit_lang = enclosing.has_value();
  u32 attrs_at = ps_.pos();
  DeclAttributes leading_attributes;
  // [dcl.link]: a linkage-specification has no attribute-specifier-seq.
  // (GNU attributes there are accepted, as GCC and Clang do.)
  std::vector<ast::AnnotationSema> annotations;
  const int attributes = ps_.skip_attributes(&leading_attributes, Parser::attr_std | Parser::attr_gnu, &annotations);
  if ((attributes & Parser::attr_std) && ps_.is(Tk::kw_extern) && ps_.kind(1) == Tk::string_lit) {
    s_.diag(attrs_at, Diag::attributes_not_allowed);
    return bad();
  }
  if (ps_.is(Tk::kw_extern) && ps_.kind(1) == Tk::string_lit) {
    u32 at = ps_.pos() + 1;
    auto l = linkage_named(p_->region(), it_->begin + at);
    if (!l) s_.diag(at, Diag::unknown_linkage);
    lang = l.value_or(LangLinkage::cxx);
    explicit_lang = true;
    single_linkage_spec_ = true;  // [dcl.link]: it declares as if `extern` were given
    ps_.bump();
    ps_.bump();
    while (ps_.is(Tk::string_lit) && ps_.tok().has(lex::tok_flag::continued)) ps_.bump();
    ps_.skip_attributes(&leading_attributes, Parser::attr_std | Parser::attr_gnu, &annotations);
  }
  ps_.set_linkage(lang);
  if (it_->explicit_instantiation) return explicit_instantiation();
  // glibc uses these fallback declarations when __GNUC__ names an older dialect.
  // The reserved names already denote the extended types in the modes that tokenize them.
  if (s_.world().target.operating_system == ast::OperatingSystem::linux_ && ps_.is(Tk::kw_typedef)) {
    const Tk type = ps_.kind(1);
    const Tk name = ps_.kind(2);
    const bool legacy_float32 = type == Tk::kw_float && name == Tk::kw__Float32;
    const bool legacy_float64 = type == Tk::kw_double && name == Tk::kw__Float64;
    if ((legacy_float32 || legacy_float64) && ps_.kind(3) == Tk::semi) {
      ps_.skip_to_semi();
      ps_.bump();
      return;
    }
  }
  // `template<>`: an explicit specialization ([temp.expl.spec]) of a template or its member.
  if (ps_.is(Tk::kw_template) && ps_.kind(1) == Tk::less && ps_.kind(2) == Tk::greater) {
    if (ps_.kind(3) == Tk::kw_template) {
      s_.diag(ps_.pos() + 3, Diag::not_supported, Tk::kw_template);
      return bad();
    }
    ps_.bump();
    ps_.bump();
    ps_.bump();
    explicit_ = true;
    ps_.template_ids_in_declarators = true;
    ps_.skip_attributes(&leading_attributes, Parser::attr_std | Parser::attr_gnu, &annotations);
    // `template<> class-key X<args>;` declares the specialization; it is incomplete until defined.
    const Tk key = ps_.kind();
    if (class_head_alignment_ahead()) return unsupported_class_alignment();
    // `template<> class-key ns::X<args>;`, from a namespace enclosing `ns` ([temp.expl.spec]/2,
    // [dcl.meaning.general]/2.3).
    if (Parser::is_class_key(key) && (ps_.kind(1) == Tk::coloncolon ||
                                      (ps_.kind(1) == Tk::identifier && ps_.kind(2) == Tk::coloncolon))) {
      ps_.bump();
      u32 next = 0;
      const auto diags = s_.diag_count();
      bool alias_failed = false;
      const auto scope = ps_.committed_nested_name(0, next, &alias_failed);
      if (!scope || !scope->ns || scope->type || ps_.kind(next) != Tk::identifier || ps_.kind(next + 1) != Tk::less) {
        if (!alias_failed && !s_.has_error_since(diags)) s_.diag(ps_.pos(), Diag::not_supported, Tk::coloncolon);
        return bad();
      }
      for (u32 j = 0; j < next; ++j) ps_.bump();
      const NameId name = ps_.name_of(ps_.tok());
      const u32 name_at = ps_.pos();
      ps_.bump();
      auto spec = explicit_class(name, name_at, *scope->ns);
      if (!spec) return bad();
      if (!ps_.expect(Tk::semi)) return bad();
      ast::DeclSema sem = class_decl(*spec, false);
      sem.flags |= sema::decl_flag::specialization;
      if (!class_declared(sem, key, name_at)) return bad();
      return;
    }
    if (Parser::is_class_key(key) && ps_.kind(1) == Tk::identifier && ps_.kind(2) != Tk::less) {
      s_.diag(ps_.pos() + 1, Diag::specialization_needs_arguments, ps_.name_of(ps_.tok(1)));
      return bad();
    }
    if (Parser::is_class_key(key) && ps_.kind(1) == Tk::identifier && ps_.kind(2) == Tk::less) {
      ps_.bump();
      NameId name = ps_.name_of(ps_.tok());
      u32 name_at = ps_.pos();
      ps_.bump();
      auto spec = explicit_class(name, name_at);
      if (!spec) return bad();
      if (!ps_.expect(Tk::semi)) return bad();
      ast::DeclSema sem = class_decl(*spec, false);
      sem.flags |= sema::decl_flag::specialization;
      if (!class_declared(sem, key, name_at)) return bad();
      return;
    }
  }
  // A template-head ([temp.pre]): what follows declares a template or a concept.
  else if (ps_.is(Tk::kw_template)) {
    if (ps_.kind(1) != Tk::less) {
      s_.diag(ps_.pos(), Diag::not_supported, Tk::kw_template);
      return bad();
    }
    if (!ps_.template_head(0, /*keyword=*/true, /*template_parameter_head=*/false,
                           /*defer_lambda_defaults=*/true)) return bad();
    head_requires_clause();
    // `template<class U> template<class T> R X<U>::f(T)`: a member template of a class template
    // defined outside it ([temp.mem]/1); its body is in the scope of both heads.
    if (ps_.is(Tk::kw_template) && ps_.kind(1) == Tk::less) {
      p_->set_outer_heads(k_, {s_.template_scopes.front()});
      if (!ps_.template_head(1)) return bad();
      head_requires_clause();
      member_template_ = true;
      two_heads_ = true;
      // `template<int P> template<class E> template<class S> R L<P>::mapping<E>::f(S)`: a member
      // template of a member class template of a class template ([temp.mem]/1).
      if (ps_.is(Tk::kw_template) && ps_.kind(1) == Tk::less) {
        p_->set_outer_heads(k_, {s_.template_scopes[0], s_.template_scopes[1]});
        if (!ps_.template_head(2)) return bad();
        head_requires_clause();
      }
    }
    ps_.skip_attributes(&leading_attributes, Parser::attr_std | Parser::attr_gnu, &annotations);
    template_ = true;
    ps_.template_ids_in_declarators = true;  // `template<…> T v<args>`: a partial specialization
    // `template<…> concept C = constraint-expression;` ([temp.concept]).
    if (ps_.is(Tk::kw_concept)) return concept_definition();
    // `template<…> struct X;` declares a class template ([temp.class]), defined later. A class
    // template's definition can have an alignment-specifier, applied to each specialization.
    const Tk key = ps_.kind();
    if (class_head_alignment_ahead() && it_->kind != ItemKind::class_def) return unsupported_class_alignment();
    if (Parser::is_class_key(key) && ps_.kind(1) == Tk::identifier && ps_.kind(2) == Tk::semi) {
      NameId name = ps_.name_of(ps_.tok(1));
      u32 name_at = ps_.pos() + 1;
      if (s_.declared_template_param(name)) {
        s_.diag(name_at, Diag::redeclared_local, name);
        return bad();
      }
      ps_.bump();
      ps_.bump();
      ps_.bump();
      ast::DeclSema sem = class_template_decl(name, false);
      if (!class_declared(sem, key, name_at)) return bad();
      return;
    }
    // `template<…> using N = type-id;` declares an alias template ([temp.alias]).
    if (ps_.is(Tk::kw_using) && ps_.kind(1) == Tk::identifier && ps_.kind(ps_.past_attributes(2)) == Tk::equal) {
      ps_.bump();
      NameId name = ps_.name_of(ps_.tok());
      u32 name_at = ps_.pos();
      ps_.bump();
      DeclAttributes alias_attrs;
      ps_.skip_attributes(&alias_attrs);
      if (alias_attrs.has_any_init_priority()) {
        s_.diag(name_at, Diag::attributes_not_allowed);
        return bad();
      }
      ps_.bump();
      const auto begin = ps_.pos();
      const auto calls = ps_.deferred_immediate_calls();
      const auto class_calls = ps_.deferred_class_immediate_calls();
      const auto checks = ps_.deferred_argument_checks();
      const auto ranks = ps_.deferred_rank_checks();
      const auto type_arguments = ps_.deferred_alias_type_arguments();
      const auto layouts = ps_.formed_layout_arguments();
      const std::size_t closures = s_.closures.size();
      const u32 closure_aliases = s_.closure_alias_uses;
      const u32 written_decltypes = ps_.written_decltypes();
      ps_.namespace_alias_type = true;
      // A dependent `decltype` is written for the symbols of signatures that name the alias: an
      // alias template is transparent ([temp.alias]/2, Itanium C++ ABI §5.1.5.3; #1269).
      const bool writing = ps_.write_dependent_decltypes(s_.templated() && !s_.instantiating());
      auto t = [&] {
        const Parser::GccSignatureScope spelling{ps_};
        return ps_.type_id();
      }();
      ps_.write_dependent_decltypes(writing);
      ps_.namespace_alias_type = false;
      if (!t || !alias_template(name, name_at, *t)) return bad();
      sema::AliasCallPattern pattern;
      pattern.rank_checks = ps_.deferred_rank_checks() != ranks;
      pattern.qualified_type_arguments = ps_.deferred_alias_type_arguments() != type_arguments;
      using Kind = sema::AliasCallPattern::Kind;
      if (ps_.deferred_immediate_calls() != calls) {
        pattern.kind = ps_.deferred_argument_checks() == checks ? Kind::retained : Kind::may_erase;
        pattern.class_result = ps_.deferred_class_immediate_calls() != class_calls;
      } else if (!pattern.rank_checks && (!s_.templates().structural_operand(*t) || ps_.formed_layout_arguments() != layouts ||
                                          ps_.written_decltypes() != written_decltypes)) {
        // A written `decltype` has no type until the alias is read again with its arguments.
        pattern.kind = Kind::unrepresented;
      }
      // [temp.alias]/5: a lambda's closure type is each specialization's own, read again, also
      // where it is another alias template's.
      pattern.closures = s_.closures.size() != closures || s_.closure_alias_uses != closure_aliases;
      if (pattern.closures && pattern.kind == Kind::none) pattern.kind = Kind::unrepresented;
      if (pattern.kind != Kind::none || pattern.rank_checks || pattern.qualified_type_arguments)
        p_->alias_call_patterns_.emplace(decls_.back().entity, Program::AliasCallPattern{k_, begin, ps_.pos(), pattern});
      if (!ps_.expect(Tk::semi)) bad();
      return;
    }
    // `template<…> struct X<args>;` declares a partial specialization ([temp.spec.partial]).
    if (Parser::is_class_key(key) && ps_.kind(1) == Tk::identifier && ps_.kind(2) == Tk::less) {
      ps_.bump();
      NameId name = ps_.name_of(ps_.tok());
      u32 name_at = ps_.pos();
      ps_.bump();
      auto pattern = partial_class(name, name_at);
      if (!pattern) return bad();
      if (!ps_.expect(Tk::semi)) return bad();
      ast::DeclSema sem = class_decl(*pattern, false);
      sem.flags |= sema::decl_flag::template_ | sema::decl_flag::partial;
      sem.template_params = b_.seq(std::span<const ast::TemplateParamSema>(s_.template_scopes.back()));
      sem.constraints = partial_constraints_;
      if (!class_declared(sem, key, name_at)) return bad();
      return;
    }
    if (!it_->deduction_guide.empty()) return deduction_guide();
    if (ps_.is(Tk::kw_template) || Parser::is_class_key(key) ||
        ps_.is(Tk::kw_using) || ps_.is(Tk::kw_concept) || (it_->kind != ItemKind::function && !ps_.starts_declaration())) {
      ps_.unsupported(ps_.pos());
      return bad();
    }
    template_ = true;
  }
  if (!it_->deduction_guide.empty()) return deduction_guide();
  if (ps_.is(Tk::semi)) {
    if (!annotations.empty()) s_.diag(annotations.front().offset, Diag::attributes_not_allowed);
    ps_.bump();
    return;
  }
  if (ps_.is(Tk::kw_static_assert)) {
    if (!annotations.empty()) s_.diag(annotations.front().offset, Diag::attributes_not_allowed);
    return static_assert_declaration();
  }
  if (!template_ && !explicit_ && ps_.is(Tk::kw_asm)) {
    const u32 at = ps_.pos();
    if (!p_->world().target.supports(ast::NativeOperation::namespace_hidden_asm) ||
        ps_.kind(1) != Tk::l_paren || ps_.kind(2) != Tk::l_paren) {
      s_.diag(at, Diag::not_supported, Tk::kw_asm);
      return bad();
    }
    if (attributes || !annotations.empty()) {
      s_.diag(attrs_at, Diag::attributes_not_allowed);
      return bad();
    }
    const auto bytes = sema::Evaluator(s_, q_).evaluate_bytes(namespace_asm_expression());
    if (!bytes) return;
    const auto symbol = hidden_asm_symbol(*bytes);
    if (!symbol) {
      s_.diag(at, Diag::namespace_asm_directive);
      return;
    }
    asm_hidden_symbol_ = s_.ins().names.intern(*symbol);
    asm_directive_at_ = at;
    return;
  }
  if (!template_ && !explicit_ && ps_.is(Tk::kw_enum)) {
    bool scoped = ps_.kind(1) == Tk::kw_class || ps_.kind(1) == Tk::kw_struct;
    u32 name = ps_.past_attributes(scoped ? 2 : 1);
    bool qualified = ps_.kind(name) == Tk::coloncolon;
    if (qualified) ++name;
    while (ps_.kind(name) == Tk::identifier && ps_.kind(name + 1) == Tk::coloncolon) {
      qualified = true;
      name += 2;
    }
    if (ps_.kind(name) == Tk::identifier && (ps_.kind(name + 1) == Tk::semi || ps_.kind(name + 1) == Tk::colon)) {
      if (qualified) {
        s_.diag(ps_.pos() + name, Diag::qualified_opaque_enum);  // [dcl.enum]: except explicit specializations
        return bad();
      }
      return enum_declaration(EntityId::none);
    }
  }
  // `using namespace N;` and `namespace A = N;` at namespace scope ([namespace.udir],
  // [namespace.alias]).
  if (ps_.is(Tk::kw_using) && ps_.kind(1) == Tk::kw_namespace) {
    ps_.bump();
    ps_.bump();
    if (auto ns = ps_.namespace_spec()) p_->set_directive_target(k_, *ns);
    if (!ps_.expect(Tk::semi)) bad();
    return;
  }
  if (ps_.is(Tk::kw_namespace) && ps_.kind(1) == Tk::identifier && ps_.kind(2) == Tk::equal) {
    ps_.bump();
    ps_.bump();
    ps_.bump();
    auto ns = ps_.namespace_spec();
    if (!ns) return bad();
    ast::DeclSema sem = class_decl(*ns, true);
    sem.kind = ast::DeclKind::namespace_;
    sem.type = s_.builtin(sema::Builtin::void_);
    decls_.push_back(sem);
    p_->set_directive_target(k_, *ns);
    if (!ps_.expect(Tk::semi)) bad();
    return;
  }
  // A using-declaration ([namespace.udecl]): `using N::x, ::y;`, each declarator introducing
  // what qualified lookup finds at this point.
  if (ps_.is(Tk::kw_using) && ps_.kind(1) != Tk::kw_namespace && ps_.kind(1) != Tk::kw_enum &&
      !(ps_.kind(1) == Tk::identifier && ps_.kind(ps_.past_attributes(2)) == Tk::equal)) {
    ps_.bump();
    do {
      if (!using_declarator()) {
        bad();
        ps_.skip_to_semi();
        return;
      }
    } while (ps_.accept(Tk::comma));
    if (!ps_.expect(Tk::semi)) bad();
    return;
  }
  // An alias-declaration ([dcl.typedef]/2): `using T = type-id;`.
  if (ps_.is(Tk::kw_using) && ps_.kind(1) == Tk::identifier && ps_.kind(ps_.past_attributes(2)) == Tk::equal) {
    ps_.bump();
    NameId n = ps_.name_of(ps_.tok());
    u32 at = ps_.pos();
    ps_.bump();
    DeclAttributes alias_attrs = leading_attributes;
    ps_.skip_attributes(&alias_attrs);  // appertaining to the alias ([dcl.pre]/1)
    if (alias_attrs.has_any_init_priority()) {
      s_.diag(at, Diag::attributes_not_allowed);
      return bad();
    }
    ps_.bump();
    auto t = ps_.type_id();
    if (!t || !declare_alias(n, at, *t)) return bad();
    if (!ps_.expect(Tk::semi)) bad();
    return;
  }
  const u32 ctor_at = constructor_start();
  if (ctor_at == 0 ? ps_.qualified_ahead() : qualified_constructor_ahead(ctor_at)) {
    u32 next = 0;
    // The qualifier of a constructor's or destructor's declarator-id ([class.ctor.general]/1).
    auto sc = [&] {
      const sema::Sema::DeclaratorQualifierScope reading{s_};
      return ps_.nested_name(ctor_at, next);
    }();
    if (sc && sc->type && s_.types().is_class(*sc->type)) {
      NameId cname = p_->world().entities.rec(s_.types().class_of(*sc->type)).name;
      bool ctor = ps_.kind(next) == Tk::identifier && ps_.name_of(ps_.tok(next)) == cname && ps_.kind(next + 1) == Tk::l_paren;
      bool dtor = ps_.kind(next) == Tk::tilde && ps_.kind(next + 1) == Tk::identifier &&
                  ps_.name_of(ps_.tok(next + 1)) == cname;
      if (ctor || dtor) {
        sc = [&] {
          const sema::Sema::DeclaratorQualifierScope reading{s_};
          return ps_.committed_nested_name(ctor_at, next);
        }();
        if (!sc) return bad();
        auto flags = constructor_flags(ctor_at, dtor, nullptr, nullptr, nullptr, &leading_attributes);
        if (!flags) return bad();
        return out_of_class_special(*sc->type, next - ctor_at, *flags, leading_attributes);
      }
    }
  }
  if (class_head_alignment_ahead()) return aligned_class_declaration();
  if (!ps_.starts_declaration()) {
    if (lex::is_keyword(ps_.kind()) || ps_.is(Tk::l_square) || ps_.is(Tk::coloncolon))
      ps_.unsupported(ps_.pos());  // templates, using, static_assert, …
    else
      s_.diag(ps_.pos(), Diag::expected_declaration);
    return bad();
  }
  s_.defer_type_access = true;
  Parser::TypeAliasChecks return_alias_checks;
  ps_.deduced_class_ok = !template_ && !explicit_;
  ps_.leading_return_constraint_ = true;
  DeclSpec spec = template_ ? ps_.function_template_decl_specifiers(return_alias_checks) : ps_.decl_specifiers();
  ps_.deduced_class_ok = false;
  leading_attributes.merge(spec.attributes);
  spec.attributes = std::move(leading_attributes);
  if (spec.ok && spec.elaborated && s_.types().is_enum(spec.type)) {
    EntityId e = s_.types().enum_of(spec.type);
    if (!ps_.is(Tk::semi) || s_.world().entities.rec(e).scope == ns_entity()) {
      s_.settle_type_access(EntityId::none);
      s_.diag(spec.class_at, Diag::conflicting_declaration, spec.class_name);
      return bad();
    }
    // A standalone class declaration in an inner namespace introduces a name there.
    spec.type = s_.types().class_type(class_entity(spec.class_name));
    if (clashes_with_using(spec.class_name, spec.class_at, ast::DeclKind::class_, spec.type)) {
      s_.settle_type_access(EntityId::none);
      return bad();
    }
  }
  if (spec.elaborated && ps_.is(Tk::semi)) {
    s_.settle_type_access(EntityId::none);
    // `class-key identifier ;` declares the class ([dcl.type.elab]); it stays incomplete until
    // its definition. A standalone declaration introduces the name in this scope.
    ps_.bump();
    if (!annotations.empty()) s_.diag(annotations.front().offset, Diag::attributes_not_allowed);
    auto sem = class_decl(class_entity(spec.class_name), false);
    sem.annotations = b_.seq(std::span<const ast::AnnotationSema>(spec.annotations));
    if (spec.ok && !class_declared(sem, spec.class_key, spec.class_at)) return bad();
    if (!spec.ok || sema::Types::cv(spec.type) != sema::Cv::none || spec.is_static || spec.is_extern) bad();
    return;
  }
  if (!spec.ok && !spec.has_type && ps_.qualified_ahead()) {
    // A diagnosed qualified type is still at the current token.
    s_.settle_type_access(EntityId::none);
    bad();
    if (it_->kind != ItemKind::function) ps_.skip_to_semi();
    return;
  }
  spec.annotations = std::move(annotations);
  bool is_function_def = it_->kind == ItemKind::function;
  u32 declarators = 0;
  do {
    s_.defer_type_access = true;
    const bool saved_defaults = std::exchange(ps_.consteval_parameter_defaults, spec.is_consteval);
    parse::Declarator d;
    const bool abbreviated = !spec.is_typedef && abbreviated_declarator(template_, [&] {
      return template_ ? ps_.function_template_declarator(spec.type, spec.is_typedef)
                       : ps_.declarator(spec.type, false, spec.is_typedef);
    }, d);
    if (spec.is_typedef) d = ps_.declarator(spec.type, false, spec.is_typedef);
    // An abbreviated function template ([dcl.fct]/22), a function's declarator. Not yet (#286):
    // with other declarators.
    const bool second_head = std::exchange(second_head_invented_, false);
    if (abbreviated && d.ok) {
      const bool function = d.function;
      if (!function || ps_.is(Tk::comma) || declarators > 0) {
        if (function) s_.diag(d.name_at, Diag::not_supported, Tk::kw_auto);
        else s_.diag(d.name_at, Diag::auto_not_allowed);
        s_.settle_type_access(EntityId::none);
        ps_.consteval_parameter_defaults = saved_defaults;
        bad();
        ps_.skip_to_semi();
        return;
      }
      if (second_head) abbreviated_second_head();
      template_ = true;
    }
    ps_.consteval_parameter_defaults = saved_defaults;
    if (d.ok && !ps_.leading_return_constraint_ok(spec, d.type)) {
      s_.settle_type_access(EntityId::none);
      bad();
      ps_.skip_to_semi();
      return;
    }
    // [dcl.spec.auto.general]: a function with a placeholder type is the only declarator.
    if (d.ok && s_.types().has_placeholder(spec.type) && s_.types().is_function(d.type) && (declarators > 0 || ps_.is(Tk::comma))) {
      s_.diag(d.name_at, Diag::auto_not_allowed);
      s_.settle_type_access(EntityId::none);
      bad();
      ps_.skip_to_semi();
      return;
    }
    ++declarators;
    if (d.ok && d.function && !return_alias_checks.empty())
      d.type = ps_.function_with_return_alias_checks(d.type, return_alias_checks);
    bool declared = d.ok && spec.ok && d.named && declare(spec, d, lang, explicit_lang, is_function_def);
    s_.settle_type_access(EntityId::none);  // what `declare` did not settle
    if (!declared) {
      // Later declarators keep their skeleton ordinals with placeholder records.
      bad();
      if (!is_function_def) ps_.skip_to_semi();
      return;
    }
    // [temp.pre]/5: a template-declaration declares one name.
    if (template_ && ps_.is(Tk::comma)) {
      s_.diag(ps_.pos(), Diag::unexpected_token, Tk::comma);
      bad();
      ps_.skip_to_semi();
      return;
    }
  } while (!is_function_def && ps_.accept(Tk::comma));
  if (!is_function_def) {
    if (!ps_.expect(Tk::semi)) bad();
  } else if (!ps_.at_end()) {
    if (ps_.is(Tk::identifier)) s_.diag(ps_.pos(), Diag::unexpected_identifier, ps_.name_of(ps_.tok()));
    else s_.diag(ps_.pos(), Diag::unexpected_token, ps_.kind());
  }
}

auto ItemAnalysis::member_using_declarator(const ast::DeclSema& c, EntityId ce, u32 declarator) -> bool {
  sema::Types& types = s_.types();
  // [temp.res.general]/4: with `typename`, the name is a typedef-name for the member type.
  const bool typename_ = ps_.accept(Tk::kw_typename);
  const sema::Sema::ClassPrefixScope prefix(s_, ce);
  const u32 start = ps_.index();
  u32 next = 0;
  auto sc = ps_.nested_name(0, next);
  if (!sc || !(ps_.lookup_id_ahead(next) || ps_.kind(next) == Tk::kw_operator)) {
    s_.diag(ps_.pos(), Diag::not_a_namespace, ps_.is(Tk::identifier) ? ps_.name_of(ps_.tok()) : s_.no_name());
    return false;
  }
  // [namespace.udecl]/3: the nested-name-specifier names a base class. Whether a concrete class is
  // one cannot be decided before instantiation when the class has a dependent base ([temp.dep]).
  enum class Nominated { base, deferred, invalid };
  const auto nominated = [&](u32 at) -> Nominated {
    if (!sc->type || !types.is_class(*sc->type)) {
      s_.diag(at, Diag::using_not_base, sc->type ? *sc->type : s_.builtin(sema::Builtin::void_), types.class_type(ce));
      return Nominated::invalid;
    }
    const EntityId b = types.class_of(*sc->type);
    if (b == ce) {
      s_.diag(at, Diag::using_not_base, *sc->type, types.class_type(ce));
      return Nominated::invalid;
    }
    // A direct base, or a base of one: the class is not complete yet, so its base-clause's.
    std::vector<EntityId> direct;
    for (const sema::BaseRec& x : q_.defining_base_records(ce)) direct.push_back(x.cls);
    if (const auto own = p_->instantiating_bases_.find(ce); own != p_->instantiating_bases_.end())
      for (const sema::BaseRec& x : own->second)
        if (!std::ranges::contains(direct, x.cls)) direct.push_back(x.cls);
    if (std::ranges::any_of(direct, [&](EntityId d) {
          int paths = 0;
          return d == b || s_.base_path(d, b, paths).has_value();
        }))
      return Nominated::base;
    if (has_dependent_base()) return Nominated::deferred;
    s_.diag(at, Diag::using_not_base, *sc->type, types.class_type(ce));
    return Nominated::invalid;
  };
  // A member type: the declarator declares its name as a member alias of the type would, with the
  // using-declaration's access ([namespace.udecl]/16), and a dependent one names the type in each
  // specialization (#1425).
  const auto member_type = [&](NameId name, u32 at) -> bool {
    ps_.seek(start);
    const auto diags = s_.diag_count();
    ps_.member_alias_type = true;  // as a member alias-declaration's type-id is parsed
    ps_.replayed_member_alias_type = !s_.template_scopes.empty();
    const auto type = ps_.qualified_type(0, /*checked=*/true);
    ps_.replayed_member_alias_type = false;
    ps_.member_alias_type = false;
    if (!type) {
      if (!s_.has_error_since(diags)) s_.diag(at, Diag::not_a_type, name);
      return false;
    }
    ps_.take_qualified(type->second);
    while (decls_.size() < declarator) decls_.push_back(empty_declaration());
    return member_alias(c, name, at, type->first);
  };
  if (typename_) {
    const u32 at = ps_.pos() + next;
    if (ps_.kind(next) != Tk::identifier) {
      s_.diag(at, Diag::expected_type_specifier);
      return false;
    }
    const NameId name = ps_.name_of(ps_.tok(next));
    if (sc->ns) {
      s_.diag(at, Diag::using_namespace_member, name);
      return false;
    }
    if (sc->type && !types.is_dependent(*sc->type) && nominated(at) == Nominated::invalid) return false;
    return member_type(name, at);
  }
  // [class.qual]/2: the identifier or template-name of the nested-name-specifier's last
  // component. A declarator of the same name names the nominated class's constructors.
  std::optional<NameId> last_component;
  for (u32 j = 0, depth = 0; j < next; ++j) {
    const Tk kind = ps_.kind(j);
    if (kind == Tk::less) ++depth;
    else if (kind == Tk::greater && depth) --depth;
    else if (kind == Tk::greatergreater) depth = depth > 2 ? depth - 2 : 0;
    else if (kind == Tk::identifier && depth == 0) last_component = ps_.name_of(ps_.tok(j));
  }
  for (u32 j = 0; j < next; ++j) ps_.bump();
  const u32 at = ps_.pos();
  std::optional<NameId> name;
  std::optional<QualType> conversion;
  if (ps_.conversion_id_ahead()) {
    ps_.bump();
    conversion = ps_.conversion_type_id();
    if (!conversion) return false;
    name = s_.ins().names.intern(lex::conversion_function_name);
  } else if (ps_.is(Tk::kw_operator) && !ps_.literal_operator_ahead()) {
    name = ps_.operator_function_name();
  } else {
    name = ps_.lookup_id();
  }
  if (!name) return false;
  if (sc->ns) {
    s_.diag(at, Diag::using_namespace_member, *name);
    return false;
  }
  auto defer_dependent_using = [&]() -> bool {
    // [namespace.udecl]/8, [basic.scope.scope]/4: a repeated dependent member using-declarator
    // (same canonical qualifier, name, and non-dependent conversion target) is ill-formed in the
    // template definition.
    if (!conversion || !types.is_dependent(*conversion)) {
      const Program::DependentUsingKey key{
          types.canonical(*sc->type), *name,
          conversion ? std::optional(types.canonical(*conversion)) : std::nullopt};
      auto& seen_here = p_->dependent_member_using_keys_[{k_, std::to_underlying(ce)}];
      if (std::ranges::contains(seen_here, key)) {
        s_.diag(at, Diag::redeclared_member, *name);
        return false;
      }
      for (u32 m : p_->items().items[it_->parent].members) {
        if (m == k_) break;
        if (p_->items().items[m].kind == ItemKind::access_spec ||
            p_->region().tokens[p_->items().items[m].declaration_begin()].kind != Tk::kw_using)
          continue;
        if (!p_->class_patterns_.contains(std::to_underlying(ce)) && !p_->running(m)) p_->item_sema(m);
        const auto earlier = p_->dependent_member_using_keys_.find({m, std::to_underlying(ce)});
        if (earlier != p_->dependent_member_using_keys_.end() && std::ranges::contains(earlier->second, key)) {
          s_.diag(at, Diag::redeclared_member, *name);
          return false;
        }
      }
      seen_here.push_back(key);
    }
    p_->dependent_member_usings_[std::to_underlying(ce)].insert(*name);
    return true;
  };
  // An inheriting constructor ([namespace.udecl]/3, [class.qual]/2): the declarator repeats the
  // last component's name, as in `using B::B;` or `using base::base;` for a typedef-name.
  const bool constructors = !conversion && last_component && *name == *last_component;
  if (sc->type && (types.is_dependent(*sc->type) || (conversion && types.is_dependent(*conversion)))) {
    // Each specialization's analysis of the member names the base's constructors.
    if (constructors) return true;
    return defer_dependent_using();
  }
  switch (nominated(at)) {
    case Nominated::invalid: return false;
    case Nominated::deferred: return constructors || defer_dependent_using();
    case Nominated::base: break;
  }
  const EntityId b = types.class_of(*sc->type);
  if (constructors || *name == s_.world().entities.rec(b).name) {
    // It names a direct base ([namespace.udecl]/3).
    const bool direct = std::ranges::contains(q_.defining_base_records(ce), b, &sema::BaseRec::cls) ||
                        [&] {
                          const auto own = p_->instantiating_bases_.find(ce);
                          return own != p_->instantiating_bases_.end() &&
                                 std::ranges::contains(own->second, b, &sema::BaseRec::cls);
                        }();
    if (!direct) {
      s_.diag(at, Diag::using_not_base, *sc->type, types.class_type(ce));
      return false;
    }
    // A repeat, in this member-declaration or another of the class, redeclares it (/10).
    const bool elsewhere = std::ranges::any_of(p_->member_inheriting_ctors_, [&](const auto& entry) {
      return entry.first.first != k_ && entry.first.second == std::to_underlying(ce) && std::ranges::contains(entry.second, b);
    });
    auto& bases = p_->member_inheriting_ctors_[{k_, std::to_underlying(ce)}];
    if (elsewhere || std::ranges::contains(bases, b)) {
      s_.diag(at, Diag::redeclared_member, *name);
      return false;
    }
    bases.push_back(b);
    return true;
  }
  if (!s_.require_complete(*sc->type, at)) return false;
  const auto found = s_.find_member(b, *name);
  if (!found) {
    s_.diag(at, Diag::no_member, *name, *sc->type);
    return false;
  }
  if (found->ambiguous) {
    s_.diag(at, Diag::ambiguous_member, *name, *sc->type);
    return false;
  }
  // [namespace.udecl]/8, [basic.scope.scope]/4, [class.mem.general]/5: a member using-declarator
  // cannot repeat a declaration already named in the same class scope (earlier in the same
  // using-declarator-list or in a preceding using-declaration).
  const auto repeated_using = [&](auto& usings, auto&& named) {
    if (named(usings[{k_, std::to_underlying(ce)}])) return true;
    for (u32 m : p_->items().items[it_->parent].members) {
      if (m == k_) break;
      if (p_->items().items[m].kind == ItemKind::access_spec ||
          p_->region().tokens[p_->items().items[m].declaration_begin()].kind != Tk::kw_using)
        continue;
      // A specialization's members are analysed in order; a class's earlier ones on demand.
      if (!p_->class_patterns_.contains(std::to_underlying(ce)) && !p_->running(m)) p_->item_sema(m);
      if (const auto earlier = usings.find({m, std::to_underlying(ce)}); earlier != usings.end() && named(earlier->second))
        return true;
    }
    return false;
  };
  // A member type, data member or enumerator (#1425).
  if (!found->member || !found->member->is_function) {
    if (found->nested_type != EntityId::none && found->enumerator == EntityId::none) {
      // A member template is named with its template arguments; a using-declarator naming one
      // is not supported yet (#1425).
      const auto kind = s_.world().entities.rec(found->nested_type).kind;
      if (kind == sema::EntityKind::class_template || kind == sema::EntityKind::alias_template) {
        s_.diag(at, Diag::not_supported, Tk::kw_using);
        return false;
      }
      return member_type(*name, at);
    }
    // [namespace.udecl]/14: the declaration it names is accessible here.
    const bool accessible =
        found->via != EntityId::none          ? s_.check_access(found->via, found->access_entity(), *name, at, b)
        : found->enumerator != EntityId::none ? s_.check_access(found->owner, found->nested_type, *name, at, b)
                                              : s_.check_access(found->owner, found->access_entity(), *name, at, b);
    if (!accessible) return false;
    const EntityId declaration = found->entity();
    if (repeated_using(p_->member_using_values_, [&](const std::vector<Program::UsingValue>& list) {
          return std::ranges::contains(list, declaration, &Program::UsingValue::declaration);
        })) {
      s_.diag(at, Diag::redeclared_member, *name);
      return false;
    }
    p_->member_using_values_[{k_, std::to_underlying(ce)}].push_back({*name, b, declaration, found->access_entity()});
    return true;
  }
  std::vector<const sema::MemberDeclRec*> functions = s_.member_functions(found->owner, *name);
  if (conversion)
    std::erase_if(functions, [&](const sema::MemberDeclRec* f) {
      return types.canonical(types.rec(f->type).inner) != types.canonical(*conversion);
    });
  if (functions.empty()) {
    s_.diag(at, Diag::no_member, *name, *sc->type);
    return false;
  }
  // [namespace.udecl]/14: each declaration it names is accessible here.
  for (const sema::MemberDeclRec* f : functions)
    if (!s_.check_access(found->owner, f->entity, *name, at, b)) return false;
  if (repeated_using(p_->member_usings_, [&](const std::vector<sema::MemberDeclRec>& list) {
        return std::ranges::any_of(functions, [&](const sema::MemberDeclRec* f) {
          return std::ranges::contains(list, f->entity, &sema::MemberDeclRec::entity);
        });
      })) {
    s_.diag(at, Diag::redeclared_member, *name);
    return false;
  }
  std::vector<sema::MemberDeclRec>& introduced = p_->member_usings_[{k_, std::to_underlying(ce)}];
  for (const sema::MemberDeclRec* f : functions)
    if (!std::ranges::contains(introduced, f->entity, &sema::MemberDeclRec::entity)) introduced.push_back(*f);
  return true;
}

auto ItemAnalysis::using_declarator() -> bool {
  ps_.accept(Tk::kw_typename);
  u32 next = 0;
  std::optional<u32> ambiguous_module_namespace;
  auto sc = ps_.nested_name(0, next, /*member_pointer=*/false, /*checked=*/false,
                            Parser::QualifierLookup::ordinary, /*check_injected_access=*/false,
                            nullptr, nullptr, nullptr, nullptr, /*committed_type=*/false, &ambiguous_module_namespace);
  if (ambiguous_module_namespace) {
    const u32 at = *ambiguous_module_namespace;
    s_.diag(ps_.pos() + at, Diag::ambiguous_name, ps_.name_of(ps_.tok(at)));
    return false;
  }
  if (!sc || !ps_.lookup_id_ahead(next)) {
    s_.diag(ps_.pos(), Diag::not_a_namespace, ps_.is(Tk::identifier) ? ps_.name_of(ps_.tok()) : s_.no_name());
    return false;
  }
  for (u32 j = 0; j < next; ++j) ps_.bump();
  u32 at = ps_.pos();
  auto name = ps_.lookup_id();
  if (!name) return false;
  NameId n = *name;
  if (!sc->ns) {
    // [namespace.udecl]/8: a class member's only as a member-declaration; an enumerator's
    // (/7) is not supported yet.
    if (sc->type && s_.types().is_class(*sc->type)) s_.diag(at, Diag::using_class_member, n);
    else s_.diag(at, Diag::not_supported, Tk::kw_using);
    return false;
  }
  std::vector<DeclId> found;
  ast::DeclSema first{};
  const bool exported = p_->is_module_interface(k_) && p_->exported(k_);
  for (DeclId d : p_->qualified_decls(p_->world().ins.names.spelling(n), p_->namespace_path(*sc->ns), k_, false,
                                     Program::LookupNames::using_declaration, /*direct_only=*/false,
                                     /*expression_lookup=*/false, *sc->ns))
    if (auto ds = p_->decl_sema(d); ds && ds->entity != EntityId::none) {
      if (ds->kind == ast::DeclKind::namespace_) {  // [namespace.udecl]/3: it names no namespace
        s_.diag(at, Diag::using_namespace_name, n);
        return false;
      }
      if (exported && ds->kind != ast::DeclKind::type_alias && ds->linkage != ast::Linkage::external) {
        s_.diag(at, Diag::module_export_using_linkage, n);
        return false;
      }
      if (found.empty()) first = *ds;
      found.push_back(d);
    }
  if (found.empty()) {
    s_.diag(at, Diag::no_namespace_member, n);
    return false;
  }
  // [namespace.udecl]/10: a target may not conflict with a declaration of its name in this scope,
  // nor with an earlier declarator's of this using-declaration.
  std::vector<DeclId> here = p_->declared_in(p_->world().ins.names.spelling(n), p_->ns_of(k_), k_, false, true);
  for (const auto& [key, targets] : p_->using_targets_)
    if (key.first == k_ && p_->items().items[k_].names[key.second].name == p_->world().ins.names.spelling(n))
      here.insert(here.end(), targets.begin(), targets.end());
  for (DeclId p : here)
    if (auto ds = p_->decl_sema(p); ds && ds->entity != EntityId::none)
      for (DeclId f : found)
        if (auto t = p_->decl_sema(f); t && conflict(*ds, *t)) {
          s_.diag(at, Diag::conflicting_declaration, n);
          return false;
        }
  // Its own record stands for the first of them; lookup takes them all from `using_targets_`.
  p_->using_targets_[{k_, static_cast<u32>(decls_.size())}] = std::move(found);
  ast::DeclSema own = class_decl(EntityId::none, false);  // built in this item's frame
  own.kind = first.kind;
  own.type = first.type;
  decls_.push_back(own);
  return true;
}

auto ItemAnalysis::merge_defaults(std::vector<ast::ParamSema>& params, std::span<const ast::DeclSema> prior, EntityId f, const parse::Declarator& d) -> bool {
  auto given = [&](std::size_t i) { return i < d.params.size() && d.params[i].default_arg != NodeId::none; };
  // An earlier declarator of this declaration: its drafts ([dcl.fct.default]/4).
  if (auto o = s_.own_function_defaults.find(f); o != s_.own_function_defaults.end())
    for (std::size_t i = 0; i < params.size() && i < o->second.size(); ++i) {
      if (o->second[i] == NodeId::none) continue;
      if (given(i)) {
        s_.diag(d.params[i].at, Diag::default_arg_redefined);
        return false;
      }
      params[i].default_arg = o->second[i];
    }
  for (const ast::DeclSema& o : prior) {
    if (o.entity != f) continue;
    std::vector<ast::ParamSema> earlier = p_->world().ins.seqs.elements(o.params);
    for (std::size_t i = 0; i < params.size() && i < earlier.size(); ++i) {
      // A function template's later declarations add none ([dcl.fct.default]/4).
      if (given(i) && (o.flags & sema::decl_flag::template_) && earlier[i].default_arg == NodeId::none) {
        s_.diag(d.params[i].at, Diag::default_arg_template_redeclared);
        return false;
      }
      if (earlier[i].default_arg == NodeId::none) continue;
      if (given(i)) {
        s_.diag(d.params[i].at, Diag::default_arg_redefined);
        return false;
      }
      if (params[i].default_arg == NodeId::none) params[i].default_arg = b_.adopt(earlier[i].default_arg);
    }
  }
  return defaults_trail(params, d.params, d.name_at);
}

void ItemAnalysis::conflicting_type(Diag kind, u32 at, NameId name, const ast::DeclSema& earlier, QualType written) {
  const bool returns = kind == Diag::conflicting_function_return;
  const auto before = returns ? s_.types().rec(earlier.type).inner : earlier.type;
  const auto after = returns ? s_.types().rec(written).inner : written;
  auto previous = s_.types().spell(before);
  auto attempted = s_.types().spell(after);
  if (previous == attempted) {
    // Unqualified names can hide the distinction between types from different scopes.
    bool fully_spelled = true;
    const auto qualified = [&](EntityId entity) {
      std::string result;
      for (auto scope = entity; scope != EntityId::none;) {
        const auto& record = p_->world().entities.rec(scope);
        const auto name = s_.ins().names.spelling(record.name);
        if (name.empty() || name == "(anonymous)" || record.unnamed_type_ordinal || record.enum_linkage_name ||
            record.templ != EntityId::none ||
            (record.kind != sema::EntityKind::namespace_ && record.kind != sema::EntityKind::class_ &&
             record.kind != sema::EntityKind::enum_)) {
          fully_spelled = false;
          return std::string{};
        }
        result = result.empty() ? std::string(name) : std::string(name) + "::" + result;
        scope = record.scope;
      }
      return result;
    };
    previous = s_.types().spell_with_names(before, qualified);
    attempted = s_.types().spell_with_names(after, qualified);
    if (!fully_spelled || previous == attempted) {
      switch (kind) {
        case Diag::conflicting_object_type: kind = Diag::conflicting_object_type_unspelled; break;
        case Diag::conflicting_function_return: kind = Diag::conflicting_function_return_unspelled; break;
        case Diag::conflicting_alias_type: kind = Diag::conflicting_alias_type_unspelled; break;
        default: std::unreachable();
      }
      previous.clear();
      attempted.clear();
    }
  }
  const auto location = s_.diagnostic_location(at);
  engine::Diagnostic report{location, sema::diag_id(kind), {s_.arg(name)}, engine::DiagnosticRange{location, 1}};
  if (!previous.empty() && !attempted.empty()) {
    report.args.push_back(s_.arg(s_.ins().names.intern(attempted)));
    report.args.push_back(s_.arg(s_.ins().names.intern(previous)));
  }
  if (const auto prior = p_->diagnostic_declaration(earlier.entity, earlier.type, k_))
    report.notes.push_back({engine::DiagnosticRange{*prior, 1}, sema::diag_id(Diag::earlier_declaration), {}});
  const auto help = returns ? Diag::conflicting_return_help : Diag::conflicting_type_help;
  report.notes.push_back({{}, sema::diag_id(help), {}, true});
  s_.emit_diagnostic(std::move(report));
}

auto ItemAnalysis::declare_alias(NameId name, u32 at, QualType type) -> bool {
  sema::Types& types = s_.types();
  if (types.has_placeholder(type)) {  // [dcl.spec.auto.general]/6: no placeholder in a typedef
    s_.diag(at, Diag::auto_not_allowed);
    return false;
  }
  auto clashes = [&](const ast::DeclSema& o) {
    bool same_type = (o.kind == ast::DeclKind::type_alias || o.kind == ast::DeclKind::class_ || o.kind == ast::DeclKind::enum_) &&
                     types.canonical(o.type) == types.canonical(type);
    return !same_type;
  };
  const auto report_clash = [&](const ast::DeclSema& earlier) {
    if (earlier.kind == ast::DeclKind::type_alias && !(earlier.flags & sema::decl_flag::template_))
      conflicting_type(Diag::conflicting_alias_type, at, name, earlier, type);
    else
      s_.diag(at, Diag::conflicting_declaration, name);
  };
  for (DeclId p : q_.visible_decls(name))
    if (auto ds = p_->decl_sema(p); ds && ds->entity != EntityId::none && same_scope(*ds) && clashes(*ds)) {
      report_clash(*ds);
      return false;
    }
  for (const auto& o : s_.own)
    if (o.name == name && clashes(o.sema)) {
      report_clash(o.sema);
      return false;
    }
  if (clashes_with_using(name, at, ast::DeclKind::type_alias, type)) return false;
  ast::DeclSema sem = class_decl(s_.world().entities.entity({sema::EntityKind::type_alias, name, {}, LangLinkage::cxx,
                                                               ast::Linkage::none, {}, ns_entity()}),
                                 false);
  sem.kind = ast::DeclKind::type_alias;
  sem.type = type;
  sem.linkage = ast::Linkage::none;
  decls_.push_back(sem);
  s_.own.push_back({name, sem});
  p_->declared(sem, k_);
  return true;
}

auto ItemAnalysis::partial_arguments(const ast::DeclSema& tmpl, std::span<const ast::TemplateArg> args, u32 at) -> std::optional<std::vector<ast::TemplateArg>> {
  NameId name = s_.world().entities.rec(tmpl.entity).name;
  auto full = s_.template_arguments(tmpl, args, at);
  if (!full) return std::nullopt;
  std::vector<ast::TemplateParamSema> params = s_.world().ins.seqs.elements(tmpl.template_params);
  const std::vector<ast::TemplateParamSema>& head = s_.template_scopes.back();
  sema::Templates t = s_.templates();
  auto& values = s_.world().ins.values;
  // /9.3: the arguments are not the primary template's own, its parameters in order.
  bool own = full->size() == head.size();
  for (std::size_t i = 0; own && i < full->size(); ++i) {
    const ast::TemplateArg& a = (*full)[i];
    sema::TypeRec r = s_.types().rec(a.type);
    own = a.kind == ast::TemplateArgKind::type
              ? r.kind == sema::TypeKind::template_param && r.index == i && head[i].kind == a.kind &&
                    sema::Types::cv(s_.types().canonical(a.type)) == sema::Cv::none
              : values.is<ast::VDepParam>(a.value) && values.get<ast::VDepParam>(a.value).index == i;
  }
  // A partial specialization's associated constraints and their fingerprint, for its identity,
  // its matching and its ordering (Fable's decision on #234).
  partial_constraints_ = partial_constraints(partial_constraints_fp_);
  // C++20: arguments that are the primary's own are allowed when the partial specialization is
  // more constrained ([temp.spec.partial]/9.3, [temp.func.order]/6.2).
  if (own && !t.more_specialized_partial(head, *full, params, t.own_args(params), partial_constraints_, tmpl.constraints)) {
    s_.diag(at, Diag::partial_same_as_primary, name);
    return std::nullopt;
  }
  for (std::size_t i = 0; i < full->size(); ++i) {
    const ast::TemplateArg& a = (*full)[i];
    if (a.kind != ast::TemplateArgKind::value || values.is<ast::VDepParam>(a.value)) continue;
    // /9.1: a non-type argument is a parameter, or depends on none.
    if (values.is_dependent(a.value)) {
      s_.diag(at, Diag::partial_argument, name);
      return std::nullopt;
    }
    // /9.2: nor does its parameter's type, for the specialization's arguments.
    auto pt = t.substitute(params[i].type, sema::Bindings::of(params.empty() ? 0 : params[0].depth, *full));
    if (pt && s_.types().is_dependent(*pt)) {
      s_.diag(at, Diag::partial_argument_type, name);
      return std::nullopt;
    }
  }
  // Each of its parameters is deduced from its arguments, and it is more specialized than the
  // primary template ([temp.spec.partial.general]).
  if (!t.deducible(head, *full)) {
    s_.diag(at, Diag::partial_not_deducible, name);
    return std::nullopt;
  }
  std::vector<ast::TemplateArg> primary = t.own_args(params);
  if (!t.more_specialized_partial(head, *full, params, primary, partial_constraints_, tmpl.constraints)) {
    // GCC accepts a direct permutation of type parameters even though it does not specialize
    // the primary. An unchanged argument list was already checked above.
    const bool gcc_permutation = s_.compatibility() == ast::Compatibility::gcc &&
        full->size() == head.size() && head.size() == params.size() &&
        std::ranges::all_of(params, [](const auto& p) { return p.kind == ast::TemplateArgKind::type && !p.pack; }) &&
        std::ranges::all_of(*full, [&](const auto& a) {
          if (a.kind != ast::TemplateArgKind::type) return false;
          const auto r = s_.types().rec(a.type);
          return r.kind == sema::TypeKind::template_param && r.index < head.size() &&
                 head[r.index].kind == a.kind && head[r.index].depth == r.depth && !head[r.index].pack &&
                 sema::Types::cv(s_.types().canonical(a.type)) == sema::Cv::none;
        });
    if (!gcc_permutation) {
      s_.diag(at, Diag::partial_not_more_specialized, name);
      return std::nullopt;
    }
  }
  return full;
}

namespace {

// [class.pre]: the class-virt-specifier `final` after a class-head-name. Whether one was read, or
// nullopt after a diagnosed second one.
auto class_virt_specifier(Parser& ps, Program& p, sema::Sema& s) -> std::optional<bool> {
  const auto final_here = [&] { return ps.is(Tk::identifier) && p.region().name(ps.tok()) == "final"; };
  if (!final_here()) return false;
  ps.bump();
  if (final_here()) {
    s.diag(ps.pos(), Diag::duplicate_final);
    return std::nullopt;
  }
  return true;
}

}  // namespace

auto ItemAnalysis::partial_class_definition(Tk key, NameId name, u32 name_at) -> void {
  auto spec = partial_class(name, name_at);
  if (!spec) return bad();
  EntityId pattern = *spec;
  std::optional<bool> is_final = class_virt_specifier(ps_, *p_, s_);
  if (!is_final) return bad();
  // Its base-clause, as a class template's: a dependent base is substituted with the deduced
  // arguments when a specialization it matches is instantiated (`instantiate_base`).
  std::vector<sema::BaseRec> bases;
  std::vector<Program::ClassBasePattern> base_pattern;
  if (!inst_) {
    if (ps_.is(Tk::colon) && !specialization_base_clause(key, name, pattern, bases, base_pattern)) return bad();
    if (!ps_.is(Tk::l_brace)) {
      ps_.unsupported(ps_.pos());
      return bad();
    }
  }
  if (auto prior = p_->declaration(pattern, k_); prior && (prior->flags & sema::decl_flag::definition)) {
    s_.diag(name_at, Diag::class_redefinition, name);
    return bad();
  }
  ast::DeclSema sem = class_decl(pattern, true);
  sem.flags |= sema::decl_flag::template_ | sema::decl_flag::partial;
  sem.is_final = *is_final;
  sem.template_params = b_.seq(std::span<const ast::TemplateParamSema>(s_.template_scopes.back()));
  sem.constraints = partial_constraints_;
  if (!class_declared(sem, key, name_at)) return bad();
  if (!inst_) {
    if (!bases.empty()) p_->set_bases(pattern, std::move(bases));
    if (!base_pattern.empty()) p_->class_base_patterns_.emplace(k_, std::move(base_pattern));
    p_->current_instantiation(pattern, k_, sem);
  }
  ps_.seek(it_->brace_end);
  ps_.skip_attributes(nullptr, 0, nullptr, false, Parser::attr_gnu);
  q_.own_class_complete = true;
  if (ps_.at_end()) {
    ps_.expect_class_semicolon();  // the `;` is missing ([class.pre]/1)
  } else if (!ps_.accept(Tk::semi)) {
    ps_.unsupported(ps_.pos());  // declarators after a partial specialization
    bad();
  }
}

auto ItemAnalysis::explicit_class_definition(Tk key, NameId name, u32 name_at, std::optional<EntityId> ns) -> void {
  auto spec = explicit_class(name, name_at, ns);
  if (!spec) return bad();
  std::optional<bool> is_final = class_virt_specifier(ps_, *p_, s_);
  if (!is_final) return bad();
  std::vector<sema::BaseRec> bases;
  std::vector<Program::ClassBasePattern> no_pattern;  // the class is not a template
  if (ps_.is(Tk::colon) && !specialization_base_clause(key, name, *spec, bases, no_pattern)) return bad();
  if (!ps_.is(Tk::l_brace)) {
    ps_.unsupported(ps_.pos());
    return bad();
  }
  if (auto prior = p_->declaration(*spec, k_); prior && (prior->flags & sema::decl_flag::definition)) {
    s_.diag(name_at, Diag::class_redefinition, name);
    return bad();
  }
  ast::DeclSema sem = class_decl(*spec, true);
  sem.flags |= sema::decl_flag::specialization;
  sem.is_final = *is_final;
  if (!class_declared(sem, key, name_at)) return bad();
  if (!bases.empty()) p_->set_bases(*spec, std::move(bases));
  ps_.seek(it_->brace_end);
  ps_.skip_attributes(nullptr, 0, nullptr, false, Parser::attr_gnu);
  q_.own_class_complete = true;
  if (!ps_.accept(Tk::semi)) {
    ps_.unsupported(ps_.pos());  // declarators after an explicit specialization
    bad();
  }
}

auto ItemAnalysis::alias_template(NameId name, u32 at, QualType type) -> bool {
  const std::vector<ast::TemplateParamSema>& head = s_.template_scopes.back();
  if (!pack_last(head)) {
    s_.diag(0, Diag::pack_not_last);
    return false;
  }
  for (DeclId p : q_.visible_decls(name))
    if (auto ds = p_->decl_sema(p); ds && ds->entity != EntityId::none && same_scope(*ds)) {
      s_.diag(at, Diag::conflicting_declaration, name);
      return false;
    }
  sema::EntityRec e{sema::EntityKind::alias_template, name, {}, LangLinkage::cxx, ast::Linkage::none, {}, ns_entity()};
  e.head = head_fp(head);
  ast::DeclSema sem = class_decl(s_.world().entities.entity(e), false);
  sem.kind = ast::DeclKind::type_alias;
  sem.type = type;
  sem.linkage = ast::Linkage::none;
  sem.flags = sema::decl_flag::template_;
  sem.template_params = b_.seq(std::span<const ast::TemplateParamSema>(head));
  sem.constraints = associated_constraints();
  decls_.push_back(sem);
  s_.own.push_back({name, sem});
  p_->declared(sem, k_);
  return true;
}

auto ItemAnalysis::explicit_class_instantiation(const DeclSpec& spec, u32 at, bool definition) -> void {
  if (!spec.written_type_template_id || !s_.types().is_class(spec.type)) {
    s_.diag(at, Diag::explicit_instantiation_class_template_id);
    return bad();
  }
  const EntityId cls = s_.types().class_of(spec.type);
  const auto& entities = s_.world().entities;
  const auto& name = entities.rec(cls);
  if (name.templ == EntityId::none) {
    s_.diag(at, Diag::not_a_template, name.name);
    return bad();
  }
  if (!Program::encloses(p_->ns_of(k_), p_->enclosing_namespace_path(name.scope))) {
    s_.diag(at, Diag::explicit_instantiation_namespace, name.name);
    return bad();
  }
  if (!ps_.expect(Tk::semi)) return bad();
  if (p_->explicitly_specialized(cls, k_)) return;
  if (!s_.require_complete(spec.type, at)) return bad();
  const sema::ClassRec& record = p_->classes_.rec(cls);
  if (record.layout_requires_virtual_support || record.vbase_layout ||
      std::ranges::any_of(record.members, [](const auto& member) { return !member.is_function; }) ||
      std::ranges::any_of(record.types, [&](const auto& member) {
        return member.entity != EntityId::none && entities.rec(member.entity).kind == sema::EntityKind::class_;
      })) {
    s_.diag(at, Diag::not_supported, Tk::kw_template);
    return bad();
  }
  // [temp.explicit]/9–10: only direct non-template members, and for a definition only
  // members defined at the point of instantiation. Implicit members have no pattern.
  for (const auto& member : record.members) {
    if (member.is_template || member.ineligible || p_->explicitly_specialized(member.entity, k_)) continue;
    if (member.constraints != ConstId::none && !p_->satisfied(member.constraints, k_).value_or(false)) continue;
    const auto pattern = p_->member_patterns_.find(std::to_underlying(member.entity));
    if (pattern == p_->member_patterns_.end()) continue;
    if (definition && !p_->items().items[pattern->second.item].has_body()) {
      const auto outside = p_->out_of_class_definition(member.entity, pattern->second);
      if (!outside || *outside >= k_) continue;
    }
    p_->explicitly_instantiated(member.entity, k_, definition);
    if (definition) s_.demands.push_back({member.entity, ast::Loc{s_.item(), at}});
  }
}

auto ItemAnalysis::explicit_variable_instantiation(const parse::Declarator& d, u32 at, bool definition) -> void {
  // Suppression of ordinary variable-template emission by an extern declaration is separate.
  if (!definition || d.scope.type) {
    s_.diag(d.name_at, Diag::not_supported, Tk::kw_template);
    return bad();
  }
  const auto tmpl = d.scope.ns ? s_.namespace_template(*d.scope.ns, d.name, ast::DeclKind::variable, d.name_at)
                              : s_.variable_template(d.name);
  if (!tmpl || !d.template_args) {
    s_.diag(d.name_at, Diag::not_a_template, d.name);
    return bad();
  }
  const EntityId scope = s_.world().entities.rec(tmpl->entity).scope;
  if (!Program::encloses(p_->ns_of(k_), p_->namespace_path(scope))) {
    s_.diag(d.name_at, Diag::explicit_instantiation_namespace, d.name);
    return bad();
  }
  if (!ps_.expect(Tk::semi)) return bad();
  const auto resolved = s_.resolve_variable_template_id(*tmpl, *d.template_args, d.template_args_at, ps_.pos());
  if (!resolved) return bad();
  const auto [entity, type] = *resolved;
  auto& types = s_.types();
  const auto written = types.canonical(d.unknown_bound ? types.array_unknown(d.type) : d.type);
  const auto actual = types.canonical(type);
  if (written != actual && !types.differs_only_by_missing_array_bound(written, actual)) {
    s_.diag(d.name_at, Diag::conflicting_declaration, d.name);
    return bad();
  }
  if (p_->explicitly_specialized(entity, k_)) return;
  s_.demands.push_back({entity, ast::Loc{s_.item(), at}, type});
}

auto ItemAnalysis::explicit_instantiation() -> void {
  const bool definition = !ps_.accept(Tk::kw_extern);
  const u32 at = ps_.pos();
  ps_.bump();  // `template`
  const bool class_key = Parser::is_class_key(ps_.kind());
  // An explicit instantiation of a constructor or destructor has no decl-specifier-seq.
  if (!ps_.starts_declaration()) {
    s_.diag(at, Diag::not_supported, Tk::kw_template);
    return bad();
  }
  s_.defer_type_access = true;
  ps_.template_ids_in_declarators = true;
  ps_.leading_return_constraint_ = !class_key;
  const DeclSpec spec = ps_.decl_specifiers();
  if (class_key && spec.ok && ps_.is(Tk::semi)) {
    s_.settle_type_access(EntityId::none);
    return explicit_class_instantiation(spec, at, definition);
  }
  const parse::Declarator d = spec.ok ? ps_.declarator(spec.type, false, false) : parse::Declarator{};
  s_.settle_type_access(EntityId::none);
  if (!spec.ok || !d.ok || !d.named || !ps_.leading_return_constraint_ok(spec, d.type)) {
    bad();
    ps_.skip_to_semi();
    return;
  }
  // [temp.explicit]/3: no storage class but thread_local, and not inline, constexpr or consteval.
  for (auto [given, keyword] : {std::pair{spec.is_static, Tk::kw_static}, {spec.is_extern, Tk::kw_extern},
                                {spec.is_typedef, Tk::kw_typedef}, {spec.is_inline, Tk::kw_inline},
                                {spec.is_constexpr, Tk::kw_constexpr}, {spec.is_consteval, Tk::kw_consteval},
                                {spec.is_constinit, Tk::kw_constinit}})
    if (given) {
      s_.diag(spec.begin, Diag::explicit_instantiation_specifier, keyword);
      return bad();
    }
  if (!d.function) return explicit_variable_instantiation(d, at, definition);
  if (it_->has_body()) {
    s_.diag(d.name_at, Diag::explicit_instantiation_body);
    return bad();
  }
  EntityId entity = EntityId::none;
  if (d.qualified && d.scope.type) {
    // `R X<A>::f(P)`: the member function of the class template specialization, whose
    // definition is its class template's member's ([temp.explicit]/1). A member template's is
    // not supported yet (#315).
    const QualType t = *d.scope.type;
    if (!s_.types().is_class(t) || d.template_args) {
      s_.diag(d.qualifier_at, Diag::not_supported, Tk::kw_template);
      return bad();
    }
    if (!s_.require_complete(t, d.qualifier_at)) return bad();
    const EntityId cls = s_.types().class_of(t);
    const sema::ClassRec* cr = p_->classes_.find(cls);
    if (!cr || s_.world().entities.rec(cls).templ == EntityId::none) {
      s_.diag(d.qualifier_at, Diag::not_a_template, s_.world().entities.rec(cls).name);
      return bad();
    }
    for (const sema::MemberDeclRec& r : cr->members)
      if (r.name == d.name && r.is_function && !r.is_template && s_.types().canonical(r.type) == s_.types().canonical(d.type))
        entity = r.entity;
    if (entity == EntityId::none) {
      s_.diag(d.name_at, Diag::no_member_declared, d.name, t);
      return bad();
    }
  } else {
    // `R f<A>(P)` or `R f(P)`: the specialization of the function template it can be, the most
    // specialized of several ([temp.explicit]/8, [temp.deduct.decl]).
    sema::Templates t = s_.templates();
    const std::vector<ast::TemplateArg> given = d.template_args.value_or(std::vector<ast::TemplateArg>{});
    std::vector<std::pair<ast::DeclSema, std::vector<ast::TemplateArg>>> found;
    const auto consider = [&](const ast::DeclSema& candidate) {
      if (candidate.kind != ast::DeclKind::function || !(candidate.flags & sema::decl_flag::template_) ||
          std::ranges::any_of(found, [&](const auto& f) { return f.first.entity == candidate.entity; })) return;
      if (auto args = t.deduce_declaration(candidate, d.type, given))
        found.push_back({candidate, std::move(*args)});
    };
    if (d.qualified && d.scope.ns) {
      for (const auto& candidate : q_.namespace_members(*d.scope.ns, d.name)) consider(candidate);
    } else {
      for (DeclId id : q_.visible_decls(d.name))
        if (const auto candidate = p_->decl_sema(id)) consider(*candidate);
    }
    if (found.empty()) {
      s_.diag(d.name_at, Diag::no_template_matches, d.name);
      return bad();
    }
    const std::size_t n = s_.types().rec(d.type).params.size();
    auto best = std::ranges::find_if(found, [&](const auto& f) {
      return std::ranges::all_of(found, [&](const auto& g) { return &f == &g || t.more_specialized(f.first, g.first, n); });
    });
    if (best == found.end()) {
      s_.diag(d.name_at, Diag::ambiguous_specialization, d.name);
      return bad();
    }
    if (d.qualified && d.scope.ns) {
      const EntityId scope = s_.world().entities.rec(best->first.entity).scope;
      if (!Program::encloses(p_->ns_of(k_), p_->namespace_path(scope))) {
        s_.diag(d.name_at, Diag::explicit_instantiation_namespace, d.name);
        return bad();
      }
    }
    entity = s_.specialization(best->first, best->second, d.type);
  }
  if (!ps_.expect(Tk::semi)) return bad();
  // An explicitly specialized one is not instantiated: the explicit instantiation names the
  // specialization and has no effect ([temp.expl.spec]/1, [temp.explicit]/7).
  if (p_->explicitly_specialized(entity, k_)) return;
  p_->explicitly_instantiated(entity, k_, definition);
  // A definition instantiates it here, used or not ([temp.explicit]/1).
  if (definition) s_.demands.push_back({entity, ast::Loc{s_.item(), at}});
}

auto ItemAnalysis::deduction_guide() -> void {
  if (explicit_ || two_heads_) {
    s_.diag(0, Diag::not_supported, Tk::kw_template);
    return bad();
  }
  sema::Types& types = s_.types();
  bool is_explicit = false;
  ConstId explicit_condition = ConstId::none;
  if (ps_.is(Tk::kw_explicit)) {
    ps_.bump();
    // A value-dependent condition waits for deduction ([over.match.funcs.general]/8).
    auto spec = ps_.explicit_specifier(/*want_atom=*/template_);
    if (!spec) return bad();
    is_explicit = spec->value.value_or(false);
    explicit_condition = spec->atom;
  }
  if (!ps_.is(Tk::identifier)) {
    s_.diag(ps_.pos(), Diag::expected_unqualified_id);
    return bad();
  }
  const NameId name = ps_.name_of(ps_.tok());
  const u32 name_at = ps_.pos();
  const EntityId templ = s_.deducible_template(name);
  if (templ == EntityId::none) {
    s_.diag(name_at, Diag::deduction_guide_template, name);
    return bad();
  }
  // [temp.deduct.guide]/3: in the class template's own target scope.
  if (s_.world().entities.rec(templ).scope != ns_entity()) {
    s_.diag(name_at, Diag::deduction_guide_scope, name);
    return bad();
  }
  ps_.bump();
  bool ok = true;
  auto fs = ps_.function_suffix(ok);
  if (!ok) return bad();
  if (fs.cv != sema::Cv::none) {
    s_.diag(name_at, Diag::cv_on_non_member);
    return bad();
  }
  if (!ps_.expect(Tk::arrow)) return bad();
  const u32 result_at = ps_.pos();
  const bool outer_guide = std::exchange(s_.deduction_guide_result, true);
  auto result = ps_.type_id();
  s_.deduction_guide_result = outer_guide;
  if (!result) return bad();
  // [temp.deduct.guide]/3: the simple-template-id names the class template.
  if (!types.is_class(*result) || s_.world().entities.rec(types.class_of(*result)).templ != templ) {
    s_.diag(result_at, Diag::deduction_guide_result, name);
    return bad();
  }
  if (template_) trailing_requires_clause(fs.params);
  if (!ps_.expect(Tk::semi)) return bad();
  std::vector<QualType> ps;
  std::vector<std::uint8_t> defaulted;
  for (const parse::Param& p : fs.params) {
    ps.push_back(p.type);
    defaulted.push_back(p.default_arg != NodeId::none);
  }
  ast::Interners& ins = s_.ins();
  ast::DeclSema sem{};
  sem.entity = EntityId::none;
  sem.kind = ast::DeclKind::function;
  sem.type = types.function(*result, ps, fs.variadic, LangLinkage::cxx);
  sem.linkage = ast::Linkage::none;
  sem.storage = ast::Storage::none;
  sem.access = ast::Access::none;
  sem.flags = template_ ? sema::decl_flag::template_ : u16(0);
  sem.attributes = ins.intern_seq(std::span<const NodeId>{});
  sem.constraint = NodeId::none;
  sem.constraints = template_ ? associated_constraints() : ConstId::none;
  sem.contracts = NodeId::none;
  sem.params = ins.intern_seq(std::span<const ast::ParamSema>{});
  sem.template_params = template_ ? ins.intern_seq(std::span<const ast::TemplateParamSema>(s_.template_scopes.back()))
                                  : ins.intern_seq(std::span<const ast::TemplateParamSema>{});
  sem.is_explicit = is_explicit;
  sem.explicit_condition = explicit_condition;
  const engine::DiagnosticRange source{s_.diagnostic_location(name_at), 1};
  p_->deduction_guides_.insert_or_assign(k_, Program::DeductionGuide{templ, {sem, std::move(defaulted), source}});
}

auto ItemAnalysis::member_requires_clause(const std::vector<parse::Param>& params, std::optional<QualType> object, bool defer_layout) -> bool {
  if (!member_template_) {
    trailing_requires_ = ConstId::none;
    trailing_constraint_ = {};
  }
  if (!ps_.is(Tk::kw_requires)) return true;
  const bool nontemplated = !member_template_ && !s_.templated();
  if (nontemplated) s_.diag(ps_.pos(), Diag::nontemplated_constraints);
  const std::size_t errors = s_.diag_count();
  const bool substitute = inst_ && !member_template_;
  sema::Bindings bound;
  if (substitute) bound = std::exchange(s_.template_args, sema::Bindings{});
  // In a specialization the clause is read in its pattern's class: the members it names, and
  // `this`, are the template's, so an expression that depends on them stays dependent and
  // nothing in it is analysed for the specialization, whose class may still be incomplete
  // ([temp.inst]/17, [temp.dep.expr]/2). Its atoms are then looked up in the specialization.
  const EntityId instance = s_.current_class;
  const EntityId pattern = substitute ? p_->class_entity(it_->parent) : EntityId::none;
  const bool in_pattern = pattern != EntityId::none && instance != EntityId::none && pattern != instance;
  if (in_pattern && object) {
    const QualType self = s_.types().pointee(*object);
    object = s_.types().pointer(s_.types().add_cv(s_.types().class_type(pattern), ast::cv_of(self)));
  }
  const EntityId saved_instantiating = in_pattern ? std::exchange(q_.instantiating, EntityId::none) : q_.instantiating;
  if (in_pattern) s_.current_class = pattern;
  const auto saved_this = std::exchange(s_.this_type, object);
  const bool saved_layout = std::exchange(ps_.defer_member_constraint_layout, defer_layout);
  trailing_requires_clause(params);
  ps_.defer_member_constraint_layout = saved_layout;
  s_.this_type = saved_this;
  if (in_pattern) {
    s_.current_class = instance;
    q_.instantiating = saved_instantiating;
    trailing_requires_ = atoms_looked_up_in(trailing_requires_, pattern, instance);
  }
  if (substitute) {
    s_.template_args = bound;
    // Nothing in it is substituted or checked with the class ([temp.inst]/17): the class may still
    // be incomplete, as a CRTP base's derived class is, and an atom checked now would keep that
    // result (#2178). Its uses substitute it (`sema::Templates::bound_constraint`).
    trailing_requires_ = s_.templates().bound_constraint(trailing_requires_, bound);
  }
  if (nontemplated) {
    trailing_requires_ = ConstId::none;
    trailing_constraint_ = {};
  }
  return s_.diag_count() == errors;
}

auto ItemAnalysis::atoms_looked_up_in(ConstId c, EntityId from, EntityId to) -> ConstId {
  auto& ins = s_.ins();
  if (c == ConstId::none) return c;
  if (ins.values.is<ast::VAtom>(c)) {
    auto a = ins.values.get<ast::VAtom>(c);
    if (a.lookup_class != from) return c;
    a.lookup_class = to;
    return ins.intern_value(a);
  }
  if (ins.values.is<ast::VFoldConstraint>(c)) {
    auto f = ins.values.get<ast::VFoldConstraint>(c);
    f.operand = atoms_looked_up_in(f.operand, from, to);
    f.expression = atoms_looked_up_in(f.expression, from, to);
    return ins.intern_value(f);
  }
  if (ins.values.is<ast::VConstraint>(c)) {
    auto v = ins.values.get<ast::VConstraint>(c);
    std::vector<ConstId> operands;
    for (ConstId o : ins.seqs.elements(v.operands)) operands.push_back(atoms_looked_up_in(o, from, to));
    v.operands = ins.intern_seq(std::span<const ConstId>(operands));
    return ins.intern_value(v);
  }
  return c;
}

auto ItemAnalysis::concept_definition() -> void {
  ps_.bump();
  if (!ps_.is(Tk::identifier)) {
    s_.diag(ps_.pos(), Diag::expected_unqualified_id);
    return bad();
  }
  NameId name = ps_.name_of(ps_.tok());
  u32 name_at = ps_.pos();
  ps_.bump();
  ps_.skip_attributes();
  if (!ps_.expect(Tk::equal)) return bad();
  if (!s_.head_constraints.empty() || head_requires_ != ConstId::none) {
    s_.diag(name_at, Diag::concept_constrained, name);
    return bad();
  }
  ConstId nf;
  {
    const sema::Sema::ClosureOwnerScope owner(s_, constraint_owner());
    nf = ps_.constraint_expression(false);
  }
  if (!ps_.expect(Tk::semi)) return bad();
  for (DeclId p : q_.visible_decls(name))
    if (auto ds = p_->decl_sema(p); ds && ds->entity != EntityId::none && same_scope(*ds)) {
      s_.diag(name_at, Diag::conflicting_declaration, name);
      return bad();
    }
  const std::vector<ast::TemplateParamSema>& head = s_.template_scopes.back();
  // A concept is a template ([temp.pre]), so its namespace name has linkage ([basic.link]).
  const auto linkage = Program::unnamed(p_->ns_of(k_)) ? ast::Linkage::internal : ast::Linkage::external;
  const auto ord = ast::make_decl_ord(ast::DeclClass::syntactic, static_cast<u32>(decls_.size()));
  sema::EntityRec e{sema::EntityKind::concept_, name, {}, LangLinkage::cxx, linkage, {p_->id(k_), ord}, ns_entity()};
  e.head = head_fp(head);
  ast::DeclSema sem = class_decl(s_.world().entities.entity(e), true);
  sem.kind = ast::DeclKind::concept_;
  sem.type = s_.builtin(sema::Builtin::bool_);
  sem.linkage = linkage;
  sem.flags = u16(sema::decl_flag::template_ | sema::decl_flag::definition);
  sem.template_params = b_.seq(std::span<const ast::TemplateParamSema>(head));
  sem.constraints = nf;
  decls_.push_back(sem);
  s_.own.push_back({name, sem});
  p_->declared(sem, k_);
}

auto ItemAnalysis::class_template_decl(NameId name, bool definition, EntityId owner) -> ast::DeclSema {
  std::vector<ast::TemplateParamSema> head = s_.template_scopes.back();
  // [temp.param]/14: in a class template's head, the parameters after one with a default
  // argument have default arguments.
  bool defaulted = false;
  for (const ast::TemplateParamSema& p : head) {
    if (defaulted && !p.has_default && !p.pack) {
      s_.diag(0, Diag::default_not_last);
      break;
    }
    defaulted = defaulted || p.has_default;
  }
  if (!pack_last(head)) s_.diag(0, Diag::pack_not_last);
  sema::EntityRec t{sema::EntityKind::class_template, name, {}, LangLinkage::cxx, ast::Linkage::external, {},
                    owner != EntityId::none ? owner : ns_entity()};
  t.head = head_fp(head);
  EntityId templ = s_.world().entities.entity(t);
  std::vector<ast::TemplateArg> own = sema::Templates(s_.world(), p_->classes_).own_args(head);
  // Another declaration of a class template of the name in this scope: the same template, which
  // gives each default argument once ([temp.param]/12); a different head declares another
  // template of one name, which [temp.pre]/7 forbids.
  for (DeclId d : q_.visible_decls(name)) {
    auto prior = p_->decl_sema(d);
    if (!prior || prior->kind != ast::DeclKind::class_ || !(prior->flags & sema::decl_flag::template_) ||
        s_.world().entities.rec(prior->entity).scope != t.scope)
      continue;
    if (prior->entity != templ) {
      s_.diag(0, Diag::conflicting_declaration, name);
      break;
    }
    std::vector<ast::TemplateParamSema> earlier = s_.world().ins.seqs.elements(prior->template_params);
    for (std::size_t i = 0; i < head.size() && i < earlier.size(); ++i)
      if (head[i].has_default && earlier[i].has_default) {
        s_.diag(0, Diag::default_redefined);
        break;
      }
  }
  ast::DeclSema sem = class_decl(s_.class_specialization(templ, own), definition);
  sem.entity = templ;
  sem.flags |= sema::decl_flag::template_;
  sem.template_params = b_.seq(std::span<const ast::TemplateParamSema>(head));
  sem.constraints = associated_constraints();
  return sem;
}

// One alignment-specifier's operand, read from just after its `(` ([dcl.align]): a type-id, for
// its alignment, or a constant-expression. Either can be a pack expansion ([temp.variadic]/5),
// read once per element when its packs are bound; while they are not, it is `dependent`. The
// parser is left at the `)`.
struct AlignmentOperand {
  bool ok = false;
  bool dependent = false;
  std::vector<Ex> values;
};

static AlignmentOperand read_alignment_operand(Parser& ps, sema::Sema& s, u32 at) {
  AlignmentOperand out;
  const u32 operand = ps.index();
  const auto one = [&]() -> Ex {
    const auto diags = s.diag_count();
    std::optional<QualType> type;
    if (ps.starts_type_id()) type = ps.type_id();
    if (type && (ps.is(Tk::r_paren) || ps.is(Tk::ellipsis))) return s.size_of(*type, true, at, ps.pos());
    s.truncate_diags(diags);
    ps.seek(operand);
    return s.promote(ps.constant_expression());
  };
  s.begin_pattern();
  const Ex e = one();
  if (!ps.is(Tk::ellipsis)) {
    s.end_pattern(false, operand, ps.index());
    if (!e.ok()) return out;
    out.ok = true;
    out.values.push_back(e);
    return out;
  }
  const u32 end = ps.index();
  std::vector<sema::PackRef> packs = s.end_pattern(true, operand, end, /*record=*/false);
  if (!e.ok()) return out;
  if (packs.empty()) {
    s.diag(ps.pos(), Diag::expansion_without_pack);
    return out;
  }
  const sema::Expansion expansion{operand, end, packs};
  const auto diags = s.diag_count();
  const auto n = s.expansion_length(expansion, at);
  if (!n) {
    if (s.diag_count() != diags) return out;  // packs of different lengths
    ps.bump();
    out.ok = out.dependent = true;
    return out;
  }
  for (std::size_t i = 0; i < *n; ++i) {
    ps.seek(operand);
    s.begin_pattern();
    s.push_frame(packs, u32(i));
    const Ex element = one();
    s.pop_frame();
    s.end_element(packs);
    if (!element.ok()) return out;
    out.values.push_back(element);
  }
  ps.seek(end);
  ps.bump();  // `...`
  out.ok = true;
  return out;
}

// The strictest class alignment ycxx represents: the largest power of two its `u8` alignment
// records hold. A member's alignment stays within the 16 bytes the native frame layouts on both
// targets support (#2149). An automatic object of a more strictly aligned class is diagnosed when
// its frame is laid out.
constexpr u64 max_class_alignment = 128;
constexpr u64 max_field_alignment = 16;

// A validated alignment value: zero or a power of two up to `max_class_alignment`, or for a
// member `max_field_alignment`. None after a diagnostic.
static std::optional<u8> alignment_value(sema::Sema& s, sema::Questions& q, const Ex& e, u32 at, bool field) {
  const auto value = s.types().is_integral(e.type()) ? sema::Evaluator(s, q).evaluate(e).value : std::nullopt;
  if (!value || !s.ins().values.is<ast::VInt>(*value)) {
    s.diag(at, field ? Diag::field_alignment_not_constant : Diag::class_alignment_not_constant);
    return std::nullopt;
  }
  const auto bits = s.ins().values.get<ast::VInt>(*value).bits;
  if (bits.hi != 0 || (bits.lo != 0 && !std::has_single_bit(bits.lo))) {
    s.diag(at, field ? Diag::field_alignment_invalid : Diag::class_alignment_invalid);
    return std::nullopt;
  }
  if (bits.lo > (field ? max_field_alignment : max_class_alignment)) {
    s.diag(at, field ? Diag::field_alignment_unsupported : Diag::class_alignment_unsupported);
    return std::nullopt;
  }
  return u8(bits.lo);
}

auto ItemAnalysis::read_alignment(std::vector<ast::AnnotationSema>& annotations, bool field, bool templated) -> std::optional<Program::ClassAlignment> {
  sema::Sema::ImmediateReferenceScope references(s_, /*allowed=*/true);
  sema::Sema::ClassAlignmentOperand operand_context(s_);
  const bool last_nonzero = !field && s_.compatibility() == ast::Compatibility::gcc;
  Program::ClassAlignment alignment;
  alignment.at = ps_.pos();
  while (ps_.is(Tk::kw_alignas)) {
    const u32 at = ps_.pos(), begin = ps_.index();
    ps_.bump();
    if (!ps_.expect(Tk::l_paren)) return std::nullopt;
    const u32 operand = ps_.index();
    const AlignmentOperand read = read_alignment_operand(ps_, s_, at);
    if (!read.ok) return std::nullopt;
    if (layout_attribute(p_->region(), operand, ps_.index())) {
      s_.diag(at, Diag::class_alignment_uncertain_layout);
      return std::nullopt;
    }
    if (!ps_.expect(Tk::r_paren)) return std::nullopt;
    alignment.specifiers.push_back({begin, ps_.index()});
    ps_.skip_attributes(nullptr, Parser::attr_std | Parser::attr_gnu, &annotations);
    const bool dependent = read.dependent || std::ranges::any_of(read.values, [&](const Ex& e) { return s_.dependent(e); });
    if (dependent) {
      if (!field && !templated) {
        s_.diag(at, Diag::not_supported, Tk::kw_alignas);
        return std::nullopt;
      }
      alignment.dependent = true;
      continue;
    }
    for (const Ex& e : read.values) {
      const auto value = alignment_value(s_, q_, e, at, field);
      if (!value) return std::nullopt;
      if (last_nonzero && *value == 0) alignment.zeros.push_back(at);
      if (last_nonzero ? *value != 0 : *value > alignment.value) {
        alignment.value = *value;
        alignment.at = at;
      }
    }
  }
  return alignment;
}

// `struct S { … } __attribute__((aligned(N)));`, as the macOS SDK's <mach/arm/_structs.h> writes
// it: the class's alignment is at least N. On a class, GNU `aligned` raises the alignment and
// never lowers it, in every mode (docs/EXTENSIONS.md). The attribute's range is applied, so the
// layout checks skip it. Any other attribute after the brace leaves `out` empty.
auto ItemAnalysis::trailing_gnu_alignment(std::optional<Program::ClassAlignment>& out) -> bool {
  const u32 back = ps_.index();
  const auto restore = [&](bool ok) {
    ps_.seek(back);
    return ok;
  };
  ps_.seek(it_->brace_end);
  const auto& region = p_->region();
  if (!ps_.is(Tk::identifier) || region.name(ps_.tok()) != "__attribute__" || ps_.kind(1) != Tk::l_paren ||
      ps_.kind(2) != Tk::l_paren || ps_.kind(3) != Tk::identifier || ps_.kind(4) != Tk::l_paren)
    return restore(true);
  if (const auto name = region.name(ps_.tok(3)); name != "aligned" && name != "__aligned__") return restore(true);
  const u32 begin = ps_.index(), at = ps_.pos();
  for (int i = 0; i < 5; ++i) ps_.bump();
  sema::Sema::ImmediateReferenceScope references(s_, /*allowed=*/true);
  sema::Sema::ClassAlignmentOperand operand_context(s_);
  const auto diags = s_.diag_count();
  const Ex e = s_.promote(ps_.constant_expression());
  if (!ps_.accept(Tk::r_paren) || !ps_.accept(Tk::r_paren) || !ps_.accept(Tk::r_paren) ||
      (ps_.is(Tk::identifier) && region.name(ps_.tok()) == "__attribute__") ||
      (ps_.is(Tk::l_square) && ps_.kind(1) == Tk::l_square)) {
    // Another shape or more attributes: the general check reports them.
    s_.truncate_diags(diags);
    return restore(true);
  }
  if (!e.ok()) return restore(false);
  const auto value = s_.types().is_integral(e.type()) ? sema::Evaluator(s_, q_).evaluate(e).value : std::nullopt;
  if (!value || !s_.ins().values.is<ast::VInt>(*value)) {
    s_.diag(at, Diag::class_alignment_not_constant);
    return restore(false);
  }
  const auto bits = s_.ins().values.get<ast::VInt>(*value).bits;
  if (bits.hi != 0 || !std::has_single_bit(bits.lo)) {
    s_.diag(at, Diag::gnu_alignment_invalid);
    return restore(false);
  }
  if (bits.lo > max_class_alignment) {
    s_.diag(at, Diag::class_alignment_unsupported);
    return restore(false);
  }
  Program::ClassAlignment alignment;
  alignment.value = u8(bits.lo);
  alignment.at = at;
  alignment.gnu = true;
  alignment.specifiers.push_back({begin, ps_.index()});
  out = std::move(alignment);
  return restore(true);
}

auto ItemAnalysis::aligned_class_declaration() -> void {
  const Tk key = ps_.kind();
  if (key == Tk::kw_union || single_linkage_spec_) return unsupported_class_alignment();
  ps_.bump();
  std::vector<ast::AnnotationSema> annotations;
  ps_.skip_attributes(nullptr, Parser::attr_std | Parser::attr_gnu, &annotations);
  auto alignment = read_alignment(annotations);
  if (!alignment) return bad();
  if (!ps_.is(Tk::identifier) || (ps_.kind(1) != Tk::semi && ps_.kind(1) != Tk::eof)) {
    s_.diag(alignment->at, Diag::attributes_not_allowed);
    return bad();
  }
  const NameId name = ps_.name_of(ps_.tok());
  const u32 at = ps_.pos();
  ps_.bump();
  if (!ps_.expect(Tk::semi)) return bad();
  auto sem = class_decl(class_entity(name), false);
  sem.annotations = b_.seq(std::span<const ast::AnnotationSema>(annotations));
  for (DeclId previous : q_.visible_decls(name))
    if (auto d = p_->decl_sema(previous); d && d->entity != EntityId::none && same_scope(*d) &&
        (d->kind == ast::DeclKind::enum_ ||
         (d->kind == ast::DeclKind::type_alias && s_.types().canonical(d->type) != s_.types().canonical(sem.type)) ||
         (d->kind == ast::DeclKind::class_ && (d->flags & sema::decl_flag::template_)))) {
      s_.diag(at, Diag::conflicting_declaration, name);
      return bad();
    }
  if (clashes_with_using(name, at, ast::DeclKind::class_, sem.type)) return bad();
  if (layout_attribute(p_->region(), it_->begin, it_->end, LayoutAttributes::affecting_layout, alignment->specifiers)) {
    s_.diag(alignment->at, Diag::not_supported, Tk::kw_alignas);
    return bad();
  }
  if (!check_class_alignment_redeclaration(std::to_underlying(sem.entity), *alignment)) return bad();
  if (!class_declared(sem, key, at)) return bad();
  p_->class_alignments_.emplace(k_, std::move(*alignment));
}

auto ItemAnalysis::check_class_alignment_redeclaration(u32 cls, const Program::ClassAlignment& alignment) -> bool {
  const auto mode = s_.compatibility();
  const auto definition = p_->class_items_.find(cls);
  const bool defined = definition != p_->class_items_.end() && definition->second < k_;
  if (mode == ast::Compatibility::gcc) {
    if (defined) {
      const u32 first = ps_.index() - ps_.pos();
      for (const auto& specifier : alignment.specifiers) s_.diag(specifier.first - first, Diag::class_alignment_ignored);
    } else {
      for (u32 at : alignment.zeros) s_.diag(at, Diag::class_alignment_zero);
    }
    return true;
  }
  const bool clang = mode == ast::Compatibility::clang;
  if (defined) {
    const auto written = p_->class_alignments_.find(definition->second);
    if (written == p_->class_alignments_.end()) {
      s_.diag(alignment.at, Diag::class_alignment_missing);
      return false;
    }
    if (clang && !alignment.value) return true;
    p_->class_def(definition->second);
    const auto& prior = written->second;
    if (!prior.natural && (prior.value || alignment.value)) {
      s_.diag(alignment.at, Diag::class_alignment_uncertain_layout);
      return false;
    }
    if (!clang && alignment.value && alignment.value < prior.natural) {
      s_.diag(alignment.at, Diag::class_alignment_weak);
      return false;
    }
    if (prior.natural && alignment.effective(prior.natural) != prior.effective(prior.natural)) {
      s_.diag(alignment.at, Diag::class_alignment_mismatch);
      return false;
    }
  } else if (clang) {
    const auto declarations = p_->decls_.find(cls);
    if (declarations != p_->decls_.end()) {
      for (const auto& [item, previous] : declarations->second) {
        if (item >= k_) continue;
        const auto written = p_->class_alignments_.find(item);
        if (written != p_->class_alignments_.end() && written->second.value != alignment.value) {
          s_.diag(alignment.at, Diag::class_alignment_mismatch);
          return false;
        }
      }
    }
  }
  return true;
}

static bool contains_function_type(const sema::Types& types, QualType t) {
  for (;;) {
    const sema::TypeRec r = types.rec(t);
    switch (r.kind) {
    case sema::TypeKind::function: return true;
    case sema::TypeKind::pointer:
    case sema::TypeKind::reference:
    case sema::TypeKind::member_pointer:
    case sema::TypeKind::array: t = r.inner; break;
    default: return false;
    }
  }
}

auto ItemAnalysis::class_definition() -> void {
  if (it_->anonymous_union_variable && it_->local_owner == items::none) return namespace_anonymous_union();
  // A template's attribute could name its parameters, which are not in scope yet.
  std::optional<Program::ClassAlignment> trailing;
  if (!ps_.is(Tk::kw_template) && !trailing_gnu_alignment(trailing)) return bad();
  const auto trailing_applied =
      trailing ? std::span<const std::pair<u32, u32>>(trailing->specifiers) : std::span<const std::pair<u32, u32>>{};
  if (!supported_definition_attributes(after_definition_attributes(), trailing_applied)) return bad();
  const bool local = it_->local_owner != items::none;  // a local class ([class.local])
  const bool nested = p_->in_class(k_);
  const EntityId owner = inst_ ? inst_->spec : nested ? p_->class_entity(it_->parent) : EntityId::none;
  if (nested && owner == EntityId::none) return bad();
  // Names in the class-head are looked up in the enclosing class first ([basic.lookup.unqual]).
  if (nested) s_.current_class = owner;
  // A class template ([temp.class]): its head, then the class-head. `template<>` defines an
  // explicit specialization ([temp.expl.spec]).
  if (ps_.is(Tk::kw_template) && ps_.kind(1) == Tk::less && ps_.kind(2) == Tk::greater) {
    ps_.bump();
    ps_.bump();
    ps_.bump();
    explicit_ = true;
  } else if (ps_.is(Tk::kw_template)) {
    if (ps_.kind(1) != Tk::less) {
      s_.diag(ps_.pos(), Diag::not_supported, Tk::kw_template);
      return bad();
    }
    // A member class template's head is one level inside its class's ([temp.mem]/1).
    if (!ps_.template_head(nested ? u16(p_->enclosing_heads(k_).size()) : 0)) return bad();
    head_requires_clause();
    // `template<int P> template<class E> class L<P>::mapping { … }`: a member class template of a
    // class template defined outside it ([temp.mem]/1, [temp.mem.class]); its members are in the
    // scope of both heads.
    if (!nested && ps_.is(Tk::kw_template) && ps_.kind(1) == Tk::less) {
      p_->set_outer_heads(k_, {s_.template_scopes.front()});
      if (!ps_.template_head(1)) return bad();
      head_requires_clause();
      two_heads_ = true;
      if (ps_.is(Tk::kw_template)) {  // a class is not a member template of a member template
        s_.diag(ps_.pos(), Diag::extraneous_template_head);
        return bad();
      }
    }
    template_ = true;
  }
  u32 at = ps_.pos();
  std::vector<ast::AnnotationSema> leading_annotations;
  ps_.skip_attributes(nullptr, Parser::attr_std | Parser::attr_gnu, &leading_annotations);
  bool td = ps_.accept(Tk::kw_typedef);  // `typedef class-specifier declarators;` ([dcl.typedef])
  Tk key = ps_.kind();
  if (!Parser::is_class_key(key)) {
    ps_.unsupported(ps_.pos());  // other specifiers before the class-key
    return bad();
  }
  ps_.bump();
  std::vector<ast::AnnotationSema> annotations;
  std::optional<Program::ClassAlignment> alignment;
  {
    const auto& region = p_->region();
    if (!template_ && !explicit_ && key != Tk::kw_union &&
        ps_.is(Tk::identifier) && region.name(ps_.tok()) == "__attribute__" && ps_.kind(1) == Tk::l_paren &&
        ps_.kind(2) == Tk::l_paren && ps_.kind(3) == Tk::identifier && ps_.kind(4) == Tk::l_paren) {
      const auto aname = region.name(ps_.tok(3));
      if (aname == "aligned" || aname == "__aligned__") {
        const u32 back = ps_.index();
        const u32 attr_begin = ps_.index(), attr_at = ps_.pos();
        for (int i = 0; i < 5; ++i) ps_.bump();
        sema::Sema::ImmediateReferenceScope references(s_, /*allowed=*/true);
        sema::Sema::ClassAlignmentOperand operand_context(s_);
        const auto diags = s_.diag_count();
        const Ex e = s_.promote(ps_.constant_expression());
        if (ps_.accept(Tk::r_paren) && ps_.accept(Tk::r_paren) && ps_.accept(Tk::r_paren)) {
          if (!e.ok()) return bad();
          const auto value = s_.types().is_integral(e.type()) ? sema::Evaluator(s_, q_).evaluate(e).value : std::nullopt;
          if (!value || !s_.ins().values.is<ast::VInt>(*value)) {
            s_.diag(attr_at, Diag::class_alignment_not_constant);
            return bad();
          }
          const auto bits = s_.ins().values.get<ast::VInt>(*value).bits;
          if (bits.hi != 0 || !std::has_single_bit(bits.lo)) {
            s_.diag(attr_at, Diag::gnu_alignment_invalid);
            return bad();
          }
          if (bits.lo > max_class_alignment) {
            s_.diag(attr_at, Diag::class_alignment_unsupported);
            return bad();
          }
          Program::ClassAlignment ca;
          ca.value = u8(bits.lo);
          ca.at = attr_at;
          ca.gnu = true;
          ca.specifiers.push_back({attr_begin, ps_.index()});
          alignment = std::move(ca);
        } else {
          s_.truncate_diags(diags);
          ps_.seek(back);
        }
      }
    }
  }
  ps_.skip_attributes(nullptr, Parser::attr_std | Parser::attr_gnu, &annotations);
  if (!annotations.empty() && (template_ || explicit_))
    s_.diag(annotations.front().offset, Diag::annotation_not_supported);
  if (ps_.is(Tk::kw_alignas) && inst_ && !template_) {
    // A member class of a class template's specialization: its alignment is the definition's,
    // evaluated when the member class is instantiated (`Program::instantiate_class_alignment`).
    while (ps_.is(Tk::kw_alignas) && ps_.kind(1) == Tk::l_paren) {
      ps_.bump();
      for (u32 depth = 0;; ps_.bump()) {
        if (ps_.at_end()) return bad();
        if (ps_.is(Tk::l_paren)) ++depth;
        else if (ps_.is(Tk::r_paren) && --depth == 0) break;
      }
      ps_.bump();
      ps_.skip_attributes(nullptr, Parser::attr_std | Parser::attr_gnu, &annotations);
    }
  }
  if (ps_.is(Tk::kw_alignas)) {
    // The operand of a class template's, a partial specialization's, or a templated member or
    // local class's alignment can be dependent: it is evaluated for each specialization
    // (`Program::instantiate_class_alignment`).
    if (key == Tk::kw_union || explicit_ || (template_ && (inst_ || local || nested))) {
      s_.diag(ps_.pos(), Diag::not_supported, Tk::kw_alignas);
      return bad();
    }
    const bool templated = template_ || ((nested || local) && !inst_ && !s_.template_scopes.empty());
    alignment = read_alignment(annotations, /*field=*/false, templated);
    if (!alignment) return bad();
    if (!ps_.is(Tk::identifier) || ps_.kind(1) == Tk::coloncolon || (ps_.kind(1) == Tk::less && !template_)) {
      s_.diag(alignment->at, Diag::not_supported, Tk::kw_alignas);
      return bad();
    }
    if (templated) {
      // The weakest alignment and the redeclaration rules are checked on each specialization.
      for (u32 zero : alignment->zeros) s_.diag(zero, Diag::class_alignment_zero);
      alignment->zeros.clear();
      p_->class_template_alignments_.emplace(k_, std::move(*alignment));
      alignment.reset();
    }
  }
  const bool has_tag = ps_.is(Tk::identifier);
  const bool has_linkage_name = !has_tag && it_->typedef_linkage_name != items::none;
  if (!has_tag && !has_linkage_name && !local && it_->unnamed_type_ordinal == items::none) {
    ps_.unsupported(ps_.pos());  // unnamed classes, attributes
    return bad();
  }
  const u32 head_index = ps_.index();
  NameId name = has_tag ? ps_.name_of(ps_.tok()) : s_.no_name();
  u32 name_at = ps_.pos();
  if (has_linkage_name) {
    name = ps_.name_of(p_->region().tokens[it_->typedef_linkage_name]);
    name_at = it_->typedef_linkage_name - it_->begin;
  }
  if (has_tag) ps_.bump();
  // `class O::I { … }`: the definition of a class declared in class O ([class.pre]/3). With a
  // template-head, `template<class T> class O<T>::I { … }` defines a member class of a class
  // template outside it ([temp.mem.class]); `O<T>` is the current instantiation.
  EntityId qualified_owner = EntityId::none;
  const bool qualified_head = ps_.is(Tk::coloncolon) ||
                              (template_ && ps_.is(Tk::less) && it_->qualifier_begin < it_->qualifier_end);
  if (qualified_head && !nested && !local && !explicit_ && !td && !alignment) {
    ps_.seek(head_index);
    qualified_owner = member_class_qualifier(name, name_at);
    if (qualified_owner == EntityId::none) return bad();
    s_.current_class = qualified_owner;  // names after the class-head-name ([basic.lookup.unqual])
  }
  // `template<> struct ns::X<args> { … }`: an explicit specialization of a class template of the
  // namespace the nested-name-specifier nominates, from a namespace enclosing it
  // ([temp.expl.spec]/2, [dcl.meaning.general]/2.3).
  std::optional<EntityId> explicit_namespace;
  if (qualified_head && explicit_ && !nested && !local && !td && !alignment) {
    ps_.seek(head_index);
    u32 next = 0;
    const auto diags = s_.diag_count();
    bool alias_failed = false;
    const auto scope = ps_.committed_nested_name(0, next, &alias_failed);
    if (!scope || !scope->ns || scope->type || ps_.kind(next) != Tk::identifier || ps_.kind(next + 1) != Tk::less) {
      if (!alias_failed && !s_.has_error_since(diags)) s_.diag(name_at, Diag::not_supported, Tk::coloncolon);
      return bad();
    }
    for (u32 j = 0; j < next; ++j) ps_.bump();
    name = ps_.name_of(ps_.tok());
    name_at = ps_.pos();
    ps_.bump();
    explicit_namespace = *scope->ns;
  }
  const bool member_class = nested || qualified_owner != EntityId::none;
  // [temp.local]/6 prohibits declaring the template under one of its parameter names.
  if (template_ && !member_class && s_.declared_template_param(name)) {
    s_.diag(name_at, Diag::redeclared_local, name);
    return bad();
  }
  // The trailing alignment applies where a head `alignas` does.
  if (trailing && (key == Tk::kw_union || local || member_class || explicit_ || template_ || alignment)) {
    s_.diag(it_->brace_end - it_->begin, Diag::post_definition_layout_attribute);
    return bad();
  }
  const auto entity_of = [&] {
    if (!has_tag) {
      sema::EntityRec entity{.kind = sema::EntityKind::class_, .name = name,
                             .scope = member_class ? owner : ns_entity()};
      entity.typedef_class_name = has_linkage_name;
      if (!has_linkage_name) {
        entity.unnamed_type_ordinal = it_->unnamed_type_ordinal;
        entity.linkage = ast::Linkage::none;
        entity.head = ast::seed("ycxx.sema.unnamed-class:" + p_->region().files.at(0));
      }
      return s_.world().entities.entity(std::move(entity));
    }
    return member_class ? nested_class_entity(name, nested ? owner : qualified_owner) : class_entity(name);
  };
  if (explicit_) return explicit_class_definition(key, name, name_at, explicit_namespace);
  if (template_ && ps_.is(Tk::less)) return partial_class_definition(key, name, name_at);
  if (key == Tk::kw_union && ps_.is(Tk::identifier) && p_->region().name(ps_.tok()) == "final") {
    ps_.unsupported(ps_.pos());
    return bad();
  }
  const std::optional<bool> virt_specifier = class_virt_specifier(ps_, *p_, s_);
  if (!virt_specifier) return bad();
  const bool is_final = *virt_specifier;
  std::vector<sema::BaseRec> bases;
  std::vector<Program::ClassBasePattern> base_pattern;
  // The class-name is declared at the end of its class-head-name ([basic.scope.pdecl]/7), so its
  // base-clause can name it as an incomplete class (`struct X : B<X>`). `read_bases` reads the
  // clause once the name is in this item's scope, and before the class is declared to the program,
  // whose completeness queries would otherwise define it with its bases unread. Its class-key is
  // recorded first: `__is_class(X)` and `__is_union(X)` apply to the incomplete class
  // ([meta.unary.cat]), as in a constraint `requires is_class_v<D>` on that base.
  std::optional<u32> base_clause_at;
  if (ps_.is(Tk::colon)) {
    if (key == Tk::kw_union) {
      s_.diag(ps_.pos(), Diag::union_with_base);  // [class.union.general]/1
      return bad();
    }
    // Instantiating the owner declares the member class. Its bases are part of its definition.
    if (!inst_) base_clause_at = ps_.index();
    ps_.seek(it_->brace_begin);
  }
  if (!ps_.is(Tk::l_brace)) {
    ps_.unsupported(ps_.pos());
    return bad();
  }
  const auto read_bases = [&] {
    if (!base_clause_at) return true;
    ps_.seek(*base_clause_at);
    if (!base_clause(key, name, bases, base_pattern, member_class ? entity_of() : EntityId::none,
                     (nested || local) && !s_.template_scopes.empty()))
      return false;
    if (!ps_.is(Tk::l_brace)) {
      ps_.unsupported(ps_.pos());
      return false;
    }
    return true;
  };
  // A non-templated class's written alignment, checked when the class is completed
  // (`Program::validate_class_alignment`).
  const auto record_alignment = [&] {
    if (!alignment) return;
    for (u32 zero : alignment->zeros) s_.diag(zero, Diag::class_alignment_zero);
    p_->class_alignments_.emplace(k_, std::move(*alignment));
    alignment.reset();
  };
  if (local) {
    // Its entity is the one its block's analysis gave it; its declarators are that block's.
    const auto* lc = p_->local_class(k_);
    if (!lc) return bad();
    ast::DeclSema sem = class_decl(lc->entity, true);
    sem.linkage = s_.world().entities.rec(lc->entity).linkage;
    sem.is_final = is_final;
    sem.annotations = b_.seq(std::span<const ast::AnnotationSema>(annotations));
    if (has_tag) s_.own.push_back({name, sem});
    if (!record_class_key(sem.entity, key, name_at) || !read_bases() || !class_declared(sem, key, name_at)) return bad();
    if (!bases.empty()) p_->set_bases(lc->entity, std::move(bases));
    if (!base_pattern.empty()) p_->class_base_patterns_.emplace(k_, std::move(base_pattern));
    record_alignment();
    return;
  }
  // A member class template defined in its class ([temp.mem]/1), or outside a class that is not
  // templated: `template<class E> class L::mapping { … }`. A template-head before a class-head
  // qualified by a class template's current instantiation instead belongs to that class template:
  // `template<class T> class O<T>::I { … }` defines a member class outside it, below.
  const bool outside_template = qualified_owner != EntityId::none && template_ &&
                                (two_heads_ || s_.world().entities.rec(qualified_owner).templ == EntityId::none);
  if ((nested || outside_template) && template_) {
    if (alignment || td) {
      s_.diag(at, Diag::not_supported, Tk::kw_template);
      return bad();
    }
    const auto read_member_bases = [&] {
      if (!read_bases()) return false;
      if (!base_pattern.empty()) p_->class_base_patterns_.emplace(k_, std::move(base_pattern));
      return true;
    };
    return member_class_template_definition(key, name, name_at, nested ? owner : qualified_owner, is_final, bases,
                                            read_member_bases);
  }
  if (member_class) {
    record_alignment();
    const auto read_member_bases = [&] {
      if (!read_bases()) return false;
      if (!base_pattern.empty()) p_->class_base_patterns_.emplace(k_, std::move(base_pattern));
      return true;
    };
    return member_class_definition(key, name, name_at, entity_of(), owner, is_final, bases, read_member_bases,
                                   annotations, leading_annotations, at, td);
  }
  if (has_tag) {
    for (DeclId p : q_.visible_decls(name))
      if (auto ds = p_->decl_sema(p); ds && ds->entity != EntityId::none && same_scope(*ds)) {
        if (ds->kind == ast::DeclKind::enum_) {
          s_.diag(name_at, Diag::conflicting_declaration, name);
          return bad();
        }
        if (ds->kind == ast::DeclKind::class_ && (ds->flags & sema::decl_flag::definition)) {
          s_.diag(name_at, Diag::class_redefinition, name);
          return bad();
        }
      }
    if (template_ ? alias_clash(name, std::nullopt) : alias_clash(name, s_.types().class_type(entity_of()))) {
      s_.diag(name_at, Diag::conflicting_declaration, name);
      return bad();
    }
    if (!template_ && clashes_with_using(name, name_at, ast::DeclKind::class_, s_.types().class_type(entity_of())))
      return bad();
  } else if (has_linkage_name) {
    const auto type = s_.types().class_type(entity_of());
    for (DeclId previous : q_.visible_decls(name))
      if (const auto d = p_->decl_sema(previous); d && d->kind == ast::DeclKind::type_alias && same_scope(*d) &&
          s_.types().canonical(d->type) == type) {
        s_.diag(name_at, Diag::class_redefinition, name);
        return bad();
      }
  }
  ast::DeclSema sem = template_ ? class_template_decl(name) : class_decl(entity_of(), true);
  if (!has_tag) sem.linkage = s_.world().entities.rec(sem.entity).linkage;
  sem.is_final = is_final;
  if (!template_) sem.annotations = b_.seq(std::span<const ast::AnnotationSema>(annotations));
  if (has_tag) s_.own.push_back({name, sem});
  if (!record_class_key(sem.entity, key, name_at) || !read_bases() || !class_declared(sem, key, name_at)) return bad();
  if (alignment) {
    record_alignment();
  } else if (trailing) {
    p_->class_alignments_.emplace(k_, std::move(*trailing));
  }
  if (!bases.empty()) p_->set_bases(s_.types().class_of(sem.type), std::move(bases));
  if (!base_pattern.empty()) p_->class_base_patterns_.emplace(k_, std::move(base_pattern));
  if (template_) p_->current_instantiation(s_.types().class_of(sem.type), k_, sem);
  // The declarators after the closing brace: `struct S { … } s, *p;`, where S is complete.
  ps_.seek(it_->brace_end);
  ps_.skip_attributes(nullptr, 0, nullptr, false, Parser::attr_gnu);
  q_.own_class_complete = true;
  if (td && !has_tag && ps_.is(Tk::semi)) {
    s_.diag(ps_.pos(), Diag::expected_unqualified_id);  // [dcl.pre]/6
    return bad();
  }
  if (ps_.accept(Tk::semi)) {
    if (!leading_annotations.empty()) s_.diag(leading_annotations.front().offset, Diag::attributes_not_allowed);
    return;
  }
  if (ps_.at_end()) {  // the `;` is missing; the definition stands ([class.pre]/1)
    ps_.expect_class_semicolon();
    return;
  }
  // Namespace names introduced by members precede the declarators after the closing brace.
  u32 after_members = k_ + 1;
  const auto& items = p_->items().items;
  while (after_members < items.size() && items[after_members].parent != items::none &&
         items[after_members].parent >= k_)
    ++after_members;
  q_.declaration_lookup_end = after_members;
  DeclSpec spec;
  spec.begin = at;
  spec.type = sem.type;
  spec.has_type = true;
  spec.is_typedef = td;
  spec.annotations = std::move(leading_annotations);
  do {
    parse::Declarator d = ps_.declarator(spec.type, false, spec.is_typedef);
    if (d.ok && d.named && td && !has_tag && contains_function_type(s_.types(), d.type)) {
      s_.diag(d.name_at, Diag::new_type_in_return_type);  // [dcl.fct]/12
      bad();
      ps_.skip_to_semi();
      return;
    }
    if (!d.ok || !d.named || !declare(spec, d, LangLinkage::cxx, false, false)) {
      bad();
      ps_.skip_to_semi();
      return;
    }
  } while (ps_.accept(Tk::comma));
  if (!ps_.expect(Tk::semi)) bad();
}

auto ItemAnalysis::namespace_anonymous_union() -> void {
  // [class.union.anon]/2: a namespace with external linkage requires written static. GCC
  // requires it in an unnamed namespace too (docs/compatibility.toml).
  const u32 at = ps_.pos();
  bool static_ = ps_.accept(Tk::kw_static);
  if (!ps_.expect(Tk::kw_union)) return bad();
  ps_.skip_attributes();
  if (!ps_.is(Tk::l_brace)) {
    ps_.unsupported(ps_.pos());
    return bad();
  }
  ps_.seek(it_->brace_end);
  ps_.skip_attributes();
  if (ps_.is(Tk::kw_static)) {
    if (static_) {
      s_.diag(ps_.pos(), Diag::duplicate_specifier, Tk::kw_static);
      return bad();
    }
    ps_.bump();
    ps_.skip_attributes();
    static_ = true;
  }
  if (!static_ && (!Program::unnamed(p_->ns_of(k_)) || s_.compatibility() == ast::Compatibility::gcc)) {
    s_.diag(at, Diag::anonymous_union_namespace_static);
    return bad();
  }
  const DeclId type_id{p_->id(k_), ast::make_decl_ord(ast::DeclClass::syntactic, 0)};
  const EntityId type_entity = s_.world().entities.entity({sema::EntityKind::class_, s_.no_name(), {}, LangLinkage::cxx,
                                                         ast::Linkage::internal, type_id, ns_entity()});
  ast::DeclSema type = class_decl(type_entity, true);
  type.linkage = ast::Linkage::internal;
  if (!class_declared(type, Tk::kw_union, at)) return bad();
  p_->class_def(k_);
  q_.own_class_complete = true;
  const auto* record = s_.anonymous_union_record(type.type, at);
  if (!record) return bad();
  const std::vector<sema::FieldRec> fields = record->fields;
  if (fields.empty() && record->unnamed_bit_fields.empty()) {
    s_.diag(at, Diag::anonymous_union_empty);
    return bad();
  }
  // The storage object's Itanium ABI name is the first named variant in declaration order.
  // With no named member there is no name to bind or mangle.
  const auto first = std::ranges::find_if(fields, [&](const auto& field) { return field.name != s_.no_name(); });
  if (first == fields.end()) return;
  const auto spelling = s_.ins().names.spelling(first->name);
  const auto indexed = std::ranges::find_if(it_->names, [&](const auto& entry) { return entry.name == spelling; });
  const u32 name_at = indexed == it_->names.end() ? at : indexed->offset;
  for (const sema::FieldRec& field : fields) {
    if (field.name == s_.no_name()) continue;
    const auto name = s_.ins().names.spelling(field.name);
    const auto member = std::ranges::find_if(it_->names, [&](const auto& entry) { return entry.name == name; });
    const u32 member_at = member == it_->names.end() ? at : member->offset;
    // [namespace.udecl]/10 checks each introduced name. Clang diagnoses this when the
    // conflicting name is used (docs/compatibility.toml).
    if (s_.compatibility() != ast::Compatibility::clang &&
        clashes_with_using(field.name, member_at, ast::DeclKind::variable, field.type)) return bad();
    for (DeclId prior : q_.visible_decls(field.name)) {
      const auto declaration = p_->decl_sema(prior);
      if (!declaration || declaration->entity == EntityId::none || !same_scope(*declaration) ||
          declaration->kind == ast::DeclKind::class_ || declaration->kind == ast::DeclKind::enum_) continue;
      s_.diag(member_at, Diag::conflicting_declaration, field.name);
      return bad();
    }
  }
  DeclSpec spec;
  spec.begin = at;
  spec.type = type.type;
  spec.has_type = true;
  spec.is_static = true;
  spec.anonymous_union_variable = true;
  parse::Declarator declarator;
  declarator.begin = at;
  declarator.named = true;
  declarator.name = first->name;
  declarator.name_at = name_at;
  declarator.type = type.type;
  if (!declare(spec, declarator, LangLinkage::cxx, false, false) || !ps_.expect(Tk::semi)) return bad();
  const EntityId storage = decls_.back().entity;
  for (const items::DeclName& entry : std::span(it_->names).subspan(2)) {
    const NameId name = s_.ins().names.intern(entry.name);
    const auto field = std::ranges::find(fields, name, &sema::FieldRec::name);
    ast::DeclSema binding = class_decl(EntityId::none, false);
    if (field != fields.end()) {
      binding.kind = ast::DeclKind::data_member;
      binding.entity = field->entity;
      binding.type = field->type;
      binding.linkage = ast::Linkage::none;
      binding.anonymous_union_object = storage;
    }
    decls_.push_back(binding);
  }
}

auto ItemAnalysis::member_class_qualifier(NameId& name, u32& name_at) -> EntityId {
  const u32 at = ps_.pos();
  u32 next = 0;
  const auto diags = s_.diag_count();
  bool alias_failed = false;
  auto scope = ps_.committed_nested_name(0, next, &alias_failed);
  if (!scope) {
    if (!alias_failed && !s_.has_error_since(diags)) s_.diag(at, Diag::expected_unqualified_id);
    return EntityId::none;
  }
  // A member class of a class template is defined outside it through the current instantiation
  // of the primary template ([temp.mem.class], [temp.dep.type]/1); a specialization replays the
  // definition with that instantiation's arguments bound (`Program::instantiate_member_class`).
  const auto template_owner = [&](EntityId c) {
    if (!template_) return false;
    if (inst_) return c == s_.world().entities.rec(inst_->spec).scope;
    return s_.types().is_dependent(*scope->type) && p_->primary_current_instantiation(c);
  };
  if (ps_.kind(next) != Tk::identifier || ps_.kind(next + 1) == Tk::coloncolon || !scope->type ||
      !s_.types().is_class(*scope->type) ||
      (s_.types().is_dependent(*scope->type) && !template_owner(s_.types().class_of(*scope->type)))) {
    s_.diag(at, Diag::not_supported, Tk::coloncolon);  // namespace-qualified and templated class heads
    return EntityId::none;
  }
  for (u32 j = 0; j < next; ++j) ps_.bump();
  name = ps_.name_of(ps_.tok());
  name_at = ps_.pos();
  ps_.bump();
  const EntityId owner = s_.types().class_of(*scope->type);
  const sema::EntityRec& o = s_.world().entities.rec(owner);
  const bool templated_owner = template_owner(owner);
  // With one template-head and a class that is not templated, the head is the member class
  // template's own: `template<class E> class L::mapping { … }` defines a member class template
  // declared in `L` ([temp.mem]/1, [class.pre]/3). With two, the first is the class template's
  // and the second the member template's: `template<int P> template<class E> class L<P>::mapping`.
  const bool member_template = template_ && !inst_ &&
                               (two_heads_ ? templated_owner && s_.template_scopes.size() == 2
                                           : !templated_owner && s_.template_scopes.size() == 1 &&
                                                 !s_.types().is_dependent(*scope->type));
  if (o.kind != sema::EntityKind::class_ || (o.templ != EntityId::none && !templated_owner) ||
      (template_ && !templated_owner && !member_template) || (two_heads_ && !member_template) ||
      !p_->is_namespace(p_->outermost_class_scope(owner))) {
    s_.diag(at, Diag::not_supported, Tk::coloncolon);  // out-of-class definitions for #1187
    return EntityId::none;
  }
  const sema::ClassRec* record = q_.is_complete(owner) ? p_->classes().find(owner) : nullptr;
  const auto declared_template = [&] {
    return std::ranges::any_of(record->alias_templates, [&](const sema::NestedType& t) {
      return t.name == name && s_.world().entities.rec(t.entity).kind == sema::EntityKind::class_template;
    });
  };
  const EntityId member = nested_class_entity(name, owner);
  if (!record || (member_template ? !declared_template()
                                  : !std::ranges::contains(record->types, member, &sema::NestedType::entity))) {
    s_.diag(name_at, Diag::no_member, name, *scope->type);
    return EntityId::none;
  }
  // The definition is in a namespace enclosing the class ([class.pre]/3).
  EntityId ns = owner;
  while (ns != EntityId::none && s_.world().entities.rec(ns).kind != sema::EntityKind::namespace_)
    ns = s_.world().entities.rec(ns).scope;
  if (!Program::encloses(p_->ns_of(k_), ns == EntityId::none ? std::string() : p_->namespace_path(ns))) {
    s_.diag(name_at, Diag::member_class_namespace, name);
    return EntityId::none;
  }
  // The members of the definition are in the scope of its template-head ([temp.mem.class]).
  if (template_ && !member_template) p_->member_class_heads_.insert_or_assign(k_, s_.template_scopes.back());
  return owner;
}

auto ItemAnalysis::member_class_definition(Tk key, NameId name, u32 name_at, EntityId entity, EntityId owner, bool is_final, std::vector<sema::BaseRec>& bases, std::function_ref<bool()> read_bases, std::vector<ast::AnnotationSema>& annotations, std::vector<ast::AnnotationSema>& leading_annotations, u32 at, bool td) -> void {
  const bool has_tag = !s_.world().entities.rec(entity).typedef_class_name;
  if (s_.declared_template_param(name)) {
    s_.diag(name_at, Diag::redeclared_local, name);
    return bad();
  }
  if (owner != EntityId::none && s_.world().entities.rec(owner).has_class_tag(name)) {  // [class.mem.general]
    s_.diag(name_at, Diag::member_named_as_class, name);
    return bad();
  }
  ast::DeclSema sem = class_decl(entity, true);
  if (has_tag && owner != EntityId::none && !set_member_class_access(sem, name, name_at)) return bad();
  // An earlier definition: in the class, whose members were analysed above, or out of class in
  // an earlier top-level item, which is analysed only when asked (#947).
  p_->ensure_declared(entity, k_);
  const auto& definitions = inst_ ? p_->class_patterns_ : p_->class_items_;
  if (const auto def = definitions.find(std::to_underlying(entity)); def != definitions.end() && def->second != k_) {
    s_.diag(name_at, Diag::class_redefinition, name);
    return bad();
  }
  sem.is_final = is_final;
  sem.annotations = b_.seq(std::span<const ast::AnnotationSema>(annotations));
  if (has_tag && owner != EntityId::none) s_.own.push_back({name, sem});
  if (!record_class_key(sem.entity, key, name_at) || !read_bases() || !class_declared(sem, key, name_at)) return bad();
  if (!bases.empty()) p_->set_bases(entity, std::move(bases));
  // The declarators after the closing brace, where the class is complete.
  ps_.seek(it_->brace_end);
  ps_.skip_attributes(nullptr, 0, nullptr, false, Parser::attr_gnu);
  q_.own_class_complete = true;
  if (ps_.accept(Tk::semi)) {
    if (!leading_annotations.empty()) s_.diag(leading_annotations.front().offset, Diag::attributes_not_allowed);
    return;
  }
  if (ps_.at_end()) {  // the `;` is missing; the definition stands ([class.pre]/1)
    ps_.expect_class_semicolon();
    return;
  }
  DeclSpec spec;
  spec.begin = at;
  spec.type = sem.type;
  spec.has_type = true;
  spec.annotations = std::move(leading_annotations);
  if (owner != EntityId::none) {
    s_.current_class = owner;
    if (!td) return member_declarators(spec, class_decl(owner, true));
    // `typedef class-specifier declarators;` in a class: member typedef-names ([dcl.typedef]).
    do {
      parse::Declarator d = ps_.declarator(spec.type, false, true);
      if (!d.ok || !d.named || d.qualified) return bad();
      if (!has_tag && contains_function_type(s_.types(), d.type)) {
        s_.diag(d.name_at, Diag::new_type_in_return_type);  // [dcl.fct]/12
        return bad();
      }
      if (!member_alias(class_decl(owner, true), d.name, d.name_at, d.type)) return bad();
    } while (ps_.accept(Tk::comma));
    if (!ps_.expect(Tk::semi)) bad();
    return;
  }
  s_.current_class = EntityId::none;
  spec.is_typedef = td;
  do {
    parse::Declarator d = ps_.declarator(spec.type, false, td);
    if (!d.ok || !d.named || !declare(spec, d, LangLinkage::cxx, false, false)) {
      bad();
      ps_.skip_to_semi();
      return;
    }
  } while (ps_.accept(Tk::comma));
  if (!ps_.expect(Tk::semi)) bad();
}

auto ItemAnalysis::member_class_template_definition(Tk key, NameId name, u32 name_at, EntityId owner, bool is_final,
                                                    std::vector<sema::BaseRec>& bases,
                                                    std::function_ref<bool()> read_bases) -> void {
  if (s_.world().entities.rec(owner).has_class_tag(name)) {  // [class.mem.general]
    s_.diag(name_at, Diag::member_named_as_class, name);
    return bad();
  }
  ast::DeclSema sem = class_template_decl(name, true, owner);
  // Defined outside its class, it has the head, default arguments and access of its declaration
  // there, and is defined once ([basic.def.odr]/1).
  const bool outside = it_->qualifier_begin < it_->qualifier_end;
  if (outside) {
    const sema::ClassRec* record = p_->classes().find(owner);
    if (!record || !std::ranges::contains(record->alias_templates, sem.entity, &sema::NestedType::entity)) {
      s_.diag(name_at, Diag::no_member, name, s_.types().class_type(owner));
      return bad();
    }
    if (const auto prior = p_->declaration(sem.entity, k_)) {
      if (prior->flags & sema::decl_flag::definition) {
        s_.diag(name_at, Diag::class_redefinition, name);
        return bad();
      }
      // [temp.param]/12: the declaration's default arguments are available, and none is given again.
      std::vector<ast::TemplateParamSema> head = s_.world().ins.seqs.elements(sem.template_params);
      const std::vector<ast::TemplateParamSema> earlier = s_.world().ins.seqs.elements(prior->template_params);
      for (std::size_t i = 0; i < head.size() && i < earlier.size(); ++i) {
        if (!earlier[i].has_default) continue;
        if (head[i].has_default) {
          s_.diag(name_at, Diag::default_redefined);
          return bad();
        }
        head[i].has_default = 1;
        head[i].default_ = earlier[i].default_;
        head[i].rank_type_default = earlier[i].rank_type_default;
      }
      sem.template_params = b_.seq(std::span<const ast::TemplateParamSema>(head));
    }
  }
  // [basic.scope.scope]/4, [temp.pre]/7: no other member of its class has its name; an earlier
  // declaration of the same template may ([temp.mem]/1, `template<class U> struct M;`).
  else if (const auto prior = q_.earlier_member(name);
           prior && !(prior->kind == ast::DeclKind::class_ && (prior->flags & sema::decl_flag::template_) &&
                      prior->entity == sem.entity)) {
    s_.diag(name_at, Diag::conflicting_declaration, name);
    return bad();
  }
  sem.is_final = is_final;
  if (!outside && !set_member_class_access(sem, name, name_at)) return bad();
  s_.own.push_back({name, sem});
  // In a specialization of the enclosing class template, the member template's pattern is the
  // definition's: its bases and current instantiation are the ones recorded there (#340).
  if (!record_class_key(sem.entity, key, name_at) || (!inst_ && !read_bases()) || !class_declared(sem, key, name_at))
    return bad();
  if (!inst_) {
    if (!bases.empty()) p_->set_bases(s_.types().class_of(sem.type), std::move(bases));
    p_->current_instantiation(s_.types().class_of(sem.type), k_, sem);
  }
  // A template declaration declares one entity: no declarators follow it ([temp.pre]/5).
  ps_.seek(it_->brace_end);
  ps_.skip_attributes(nullptr, 0, nullptr, false, Parser::attr_gnu);
  q_.own_class_complete = true;
  if (ps_.at_end()) ps_.expect_class_semicolon();  // the `;` is missing; the definition stands
  else if (!ps_.expect(Tk::semi)) bad();
}

auto ItemAnalysis::unnamed_nested_class_member() -> void {
  if (!supported_definition_attributes(after_definition_attributes())) return bad();
  const items::Item& outer = p_->items().items[it_->parent];
  // In a class template's specialization, an unnamed union is a member class of the specialization,
  // instantiated from this item when the field needs it complete ([temp.inst]/3).
  EntityId owner = inst_ ? inst_->spec : p_->class_entity(it_->parent);
  if (owner == EntityId::none) return bad();
  s_.current_class = owner;

  DeclSpec spec;
  spec.begin = ps_.pos();
  sema::Cv cv = sema::Cv::none;
  std::optional<Program::ClassAlignment> alignment;
  auto read_member_specifiers = [&](bool before_key) -> bool {
    for (;;) {
      std::vector<ast::AnnotationSema> attrs;
      ps_.skip_attributes(&spec.attributes, Parser::attr_std | Parser::attr_gnu, &attrs);
      for (auto& a : attrs) spec.annotations.push_back(std::move(a));
      if (ps_.is(Tk::kw_alignas)) {
        if (!before_key) {
          s_.diag(ps_.pos(), Diag::not_supported, Tk::kw_alignas);
          return false;
        }
        auto parsed = read_alignment(spec.annotations, /*field=*/true);
        if (!parsed) return false;
        if (!alignment) {
          alignment = std::move(parsed);
        } else {
          alignment->value = std::max(alignment->value, parsed->value);
          alignment->specifiers.insert(alignment->specifiers.end(), parsed->specifiers.begin(), parsed->specifiers.end());
          alignment->zeros.insert(alignment->zeros.end(), parsed->zeros.begin(), parsed->zeros.end());
          alignment->dependent = alignment->dependent || parsed->dependent;
        }
        continue;
      }
      if (ps_.is(Tk::kw_const)) {
        u32 p = ps_.pos();
        ps_.bump();
        if (u8(cv) & u8(sema::Cv::const_)) { s_.diag(p, Diag::duplicate_specifier, Tk::kw_const); return false; }
        cv = sema::Cv(u8(cv) | u8(sema::Cv::const_));
        continue;
      }
      if (ps_.is(Tk::kw_volatile)) {
        u32 p = ps_.pos();
        ps_.bump();
        if (u8(cv) & u8(sema::Cv::volatile_)) { s_.diag(p, Diag::duplicate_specifier, Tk::kw_volatile); return false; }
        cv = sema::Cv(u8(cv) | u8(sema::Cv::volatile_));
        continue;
      }
      if (ps_.is(Tk::kw_mutable)) {
        u32 p = ps_.pos();
        ps_.bump();
        if (spec.mutable_at) { s_.diag(p, Diag::duplicate_specifier, Tk::kw_mutable); return false; }
        spec.mutable_at = p;
        continue;
      }
      if (ps_.is(Tk::kw_static)) {
        u32 p = ps_.pos();
        ps_.bump();
        if (spec.is_static) { s_.diag(p, Diag::duplicate_specifier, Tk::kw_static); return false; }
        spec.is_static = true;
        continue;
      }
      if (ps_.is(Tk::kw_inline)) {
        u32 p = ps_.pos();
        ps_.bump();
        if (spec.is_inline) { s_.diag(p, Diag::duplicate_specifier, Tk::kw_inline); return false; }
        spec.is_inline = true;
        continue;
      }
      if (ps_.is(Tk::kw_constexpr)) {
        u32 p = ps_.pos();
        ps_.bump();
        if (spec.is_constexpr) { s_.diag(p, Diag::duplicate_specifier, Tk::kw_constexpr); return false; }
        if (spec.is_consteval) { s_.diag(p, Diag::constexpr_specifiers); return false; }
        spec.is_constexpr = true;
        continue;
      }
      if (ps_.is(Tk::kw_consteval)) {
        u32 p = ps_.pos();
        ps_.bump();
        if (spec.is_consteval) { s_.diag(p, Diag::duplicate_specifier, Tk::kw_consteval); return false; }
        if (spec.is_constexpr) { s_.diag(p, Diag::constexpr_specifiers); return false; }
        spec.is_consteval = true;
        continue;
      }
      if (ps_.is(Tk::kw_constinit)) {
        s_.diag(ps_.pos(), Diag::not_supported, Tk::kw_constinit);
        return false;
      }
      if (ps_.is(Tk::kw_typedef)) {
        u32 p = ps_.pos();
        ps_.bump();
        if (spec.is_typedef) { s_.diag(p, Diag::duplicate_specifier, Tk::kw_typedef); return false; }
        spec.is_typedef = true;
        continue;
      }
      if (before_key && ps_.is(Tk::kw_friend)) {
        s_.diag(ps_.pos(), Diag::not_supported, Tk::kw_friend);
        return false;
      }
      break;
    }
    return true;
  };
  if (!read_member_specifiers(true)) return bad();
  u32 at = ps_.pos();
  Tk key = ps_.kind();
  // An anonymous union ([class.union.anon]) has no declarator; it is an unnamed member of its
  // union type, whose members lookup finds as the enclosing class's (`Sema::direct_member`).
  const bool anonymous = it_->names.size() < 2;
  const bool is_union = key == Tk::kw_union;
  if (outer.specialization || !Parser::is_class_key(key) || (anonymous && !is_union) ||
      (!is_union && (inst_ || outer.template_depth != 0 || !p_->enclosing_heads(k_).empty()))) {
    ps_.unsupported(at);
    return bad();
  }
  ps_.bump();

  std::vector<ast::AnnotationSema> annotations;
  ps_.skip_attributes(nullptr, Parser::attr_std | Parser::attr_gnu, &annotations);
  if (ps_.is(Tk::kw_alignas)) {
    unsupported_class_alignment();
    return;
  }

  sema::EntityRec entity_rec{.kind = sema::EntityKind::class_, .name = s_.no_name(), .scope = owner,
                             .unnamed_type_ordinal = it_->unnamed_type_ordinal};
  entity_rec.linkage = s_.world().entities.rec(owner).linkage;
  EntityId entity = s_.world().entities.entity(std::move(entity_rec));

  std::vector<sema::BaseRec> bases;
  std::vector<Program::ClassBasePattern> base_pattern;
  if (ps_.is(Tk::colon)) {
    if (key == Tk::kw_union) {
      s_.diag(ps_.pos(), Diag::union_with_base);  // [class.union.general]/1
      return bad();
    }
    if (!base_clause(key, s_.no_name(), bases, base_pattern, entity, false)) return bad();
  }
  if (!ps_.is(Tk::l_brace)) {
    s_.diag(at, Diag::not_supported, key);
    return bad();
  }

  ast::DeclSema head = class_decl(entity, true);
  head.linkage = s_.world().entities.rec(entity).linkage;
  head.annotations = b_.seq(std::span<const ast::AnnotationSema>(annotations));
  if (!class_declared(head, key, at)) return bad();
  if (!bases.empty()) p_->set_bases(entity, std::move(bases));
  if (alignment && !alignment->specifiers.empty())
    p_->field_alignment_specifiers_.try_emplace(k_, alignment->specifiers);
  if (!inst_) p_->class_def(k_);

  ps_.seek(it_->brace_end);
  ps_.skip_attributes(nullptr, 0, nullptr, false, Parser::attr_gnu);
  s_.current_class = owner;
  q_.own_class_complete = true;
  if (anonymous) return anonymous_union_member(head, owner);
  if (!read_member_specifiers(false)) return bad();
  if (spec.is_typedef && (spec.is_static || spec.is_inline || spec.is_constexpr || spec.is_consteval ||
                          spec.mutable_at || alignment)) {
    s_.diag(spec.begin, Diag::conflicting_specifiers, Tk::kw_typedef);
    return bad();
  }
  spec.type = s_.types().add_cv(head.type, cv);
  spec.has_type = true;
  if (spec.is_typedef) {
    // `typedef struct { ... } *P;` in a class ([dcl.typedef]): only pointer/compound typedefs
    // keep an unnamed-type ordinal; a direct typedef-name for linkage ([dcl.typedef]/9) is not
    // supported here so we never silently mis-mangle it as `Ut_`.
    const QualType base_type = sema::Types::unqualified(s_.types().canonical(spec.type));
    do {
      parse::Declarator d = ps_.declarator(spec.type, false, true);
      if (!d.ok || !d.named || d.qualified) return bad();
      if (contains_function_type(s_.types(), d.type)) {
        s_.diag(d.name_at, Diag::new_type_in_return_type);  // [dcl.fct]/12
        return bad();
      }
      if (sema::Types::unqualified(s_.types().canonical(d.type)) == base_type) {
        s_.diag(d.name_at, Diag::not_supported, Tk::kw_typedef);
        return bad();
      }
      if (!member_alias(class_decl(owner, true), d.name, d.name_at, d.type)) return bad();
    } while (ps_.accept(Tk::comma));
    if (!ps_.expect(Tk::semi)) bad();
    return;
  }
  member_declarators(spec, class_decl(owner, true), /*fields_only=*/false, alignment);
}

auto ItemAnalysis::anonymous_union_member(const ast::DeclSema& head, EntityId owner) -> void {
  if (!ps_.expect(Tk::semi)) return bad();
  // [class.union.anon]/1: no nested type is declared within it. GCC and Clang accept an unnamed
  // union or class there, as an extension (docs/compatibility.toml).
  for (u32 m : it_->members) {
    const items::Item& member = p_->items().items[m];
    if (member.kind != ItemKind::class_def && member.kind != ItemKind::enum_def) continue;
    if (member.kind == ItemKind::class_def && member.unnamed_type_ordinal != items::none &&
        s_.compatibility() != ast::Compatibility::spec)
      continue;
    s_.diag(member.begin - it_->begin, Diag::anonymous_union_type);
    return bad();
  }
  // [class.union.anon]/1: the names of its members are declared in the enclosing class's
  // scope, so none may be declared there already, and the union declares no other members.
  if (!s_.require_complete(head.type, 0)) return bad();
  const sema::ClassRec* u = p_->classes().find(head.entity);
  if (!u) return bad();
  for (const sema::FieldRec& f : u->fields) {
    if (u->access_of(f.entity) != ast::Access::public_) {
      s_.diag(0, Diag::anonymous_union_access, f.name);
      return bad();
    }
    if (s_.ins().names.spelling(f.name).empty()) continue;
    if (member_declared(f.name)) {
      s_.diag(0, Diag::redeclared_member, f.name);
      return bad();
    }
  }
  ast::DeclSema sem = class_decl(owner, false);
  sem.kind = ast::DeclKind::data_member;
  sem.type = head.type;
  sem.linkage = ast::Linkage::none;
  sem.flags = sema::decl_flag::definition;
  sem.entity = s_.world().entities.entity(
      {sema::EntityKind::data_member, s_.no_name(), head.type, LangLinkage::cxx, ast::Linkage::none, {}, owner});
  s_.own.push_back({s_.no_name(), sem});
  declarators_.push_back(s_.node(ast::Declarator{u32(decls_.size()), {}, ConstId::none}, 0, ps_.pos()));
  decls_.push_back(sem);
}

auto ItemAnalysis::base_clause(Tk key, NameId name, std::vector<sema::BaseRec>& bases, std::vector<Program::ClassBasePattern>& pattern, EntityId self, bool replay) -> bool {
  const bool template_pattern = template_ || replay;
  ps_.bump();
  sema::Types& types = s_.types();
  do {
    ps_.skip_attributes();
    // [class.derived.general]/1: `virtual` before or after the access-specifier, each at most once.
    bool virtual_base = ps_.accept(Tk::kw_virtual);
    ast::Access access = key == Tk::kw_class ? ast::Access::private_ : ast::Access::public_;
    if (ps_.accept(Tk::kw_public)) access = ast::Access::public_;
    else if (ps_.accept(Tk::kw_protected)) access = ast::Access::protected_;
    else if (ps_.accept(Tk::kw_private)) access = ast::Access::private_;
    if (!virtual_base) virtual_base = ps_.accept(Tk::kw_virtual);
    if (ps_.is(Tk::kw_virtual) || ps_.is(Tk::kw_public) || ps_.is(Tk::kw_protected) || ps_.is(Tk::kw_private)) {
      s_.diag(ps_.pos(), Diag::duplicate_specifier, ps_.kind());
      return false;
    }
    u32 at = ps_.pos();
    if (template_pattern && !ps_.is(Tk::identifier) && !ps_.is(Tk::coloncolon) && !ps_.is(Tk::kw_decltype)) {
      ps_.unsupported(at);  // other base forms (#308)
      return false;
    }
    u32 deferred = ps_.deferred_argument_checks();
    DeclSpec spec;
    s_.begin_pattern();
    {
      AtItem::RestoreTypeTraitPattern restore{q_};
      q_.retain_type_trait_pattern = template_pattern;
      ps_.class_template_base = template_pattern;
      spec = ps_.decl_specifiers();
      ps_.class_template_base = false;
    }
    const u32 pattern_end = ps_.pos();
    const u32 ellipsis_at = ps_.pos();
    const bool is_expansion = spec.ok && spec.has_type && ps_.accept(Tk::ellipsis);
    std::vector<sema::PackRef> packs = s_.end_pattern(is_expansion, at, ellipsis_at, /*record=*/false);
    if (!spec.ok) return false;
    if (is_expansion && packs.empty()) {
      s_.diag(ellipsis_at, Diag::expansion_without_pack);
      return false;
    }
    if (!is_expansion && !packs.empty()) {
      s_.diag(at, Diag::unexpanded_pack, s_.pack_name(packs[0]));
      return false;
    }
    if (template_pattern) {
      if (!spec.has_type) {
        ps_.unsupported(pattern_end);
        return false;
      }
      Tk last = p_->region().tokens[it_->begin + pattern_end - 1].kind;
      if (last == Tk::kw_const || last == Tk::kw_volatile || spec.elaborated || spec.is_static || spec.is_extern ||
          spec.is_inline || spec.is_constexpr || spec.is_consteval || spec.is_constinit || spec.is_typedef) {
        s_.diag(pattern_end - 1, Diag::not_supported, last);
        return false;
      }
      spec.type = sema::Types::unqualified(types.canonical(spec.type));
      pattern.push_back({{spec.type, access, u8(virtual_base), u8(is_expansion)},
                         at,
                         pattern_end,
                         is_expansion || deferred != ps_.deferred_argument_checks(),
                         std::move(packs)});
      // A dependent or pack-expanded base is checked when it is substituted (`Program::instantiate_base`).
      if (is_expansion || types.is_dependent(spec.type)) continue;
    }
    if (!types.is_class(spec.type)) {
      s_.diag(at, Diag::base_not_class, spec.type);
      return false;
    }
    EntityId b = types.class_of(spec.type);
    // A class template's own pattern is dependent and returned above, so a nondependent base
    // named like it is another of its specializations, complete or not on its own.
    const bool itself = self != EntityId::none ? b == self
                        : !template_ && p_->world().entities.rec(b).name == name &&
                              p_->world().entities.rec(b).scope == ns_entity();
    if (itself) {
      s_.diag(at, Diag::incomplete_type, spec.type);  // the class itself: incomplete here
      return false;
    }
    // A polymorphic base outside the supported layouts is diagnosed where an object needs one.
    if (!complete_base_class(s_, spec.type, at)) return false;
    // A written cv-qualifier is no class-or-decltype; its type's cv is ignored ([class.derived.general]/2).
    const auto written_cv = [&](u32 token) {
      const Tk k = p_->region().tokens[it_->begin + token].kind;
      return k == Tk::kw_const || k == Tk::kw_volatile;
    };
    if (written_cv(at) || written_cv(pattern_end - 1)) {
      s_.diag(at, Diag::base_not_class, spec.type);
      return false;
    }
    if (std::ranges::any_of(bases, [&](const sema::BaseRec& r) { return r.cls == b; })) {
      s_.diag(at, Diag::duplicate_base, spec.type);
      return false;
    }
    bases.push_back({b, access, false, virtual_base});
  } while (ps_.accept(Tk::comma));
  return true;
}

auto ItemAnalysis::enum_redeclaration_ok(NameId name, u32 at, bool scoped, std::optional<QualType> fixed, bool definition) -> bool {
  sema::Types& types = s_.types();
  for (DeclId p : q_.visible_decls(name)) {
    auto ds = p_->decl_sema(p);
    if (!ds || ds->entity == EntityId::none || !same_scope(*ds)) continue;
    if (ds->kind == ast::DeclKind::class_ || ds->kind == ast::DeclKind::namespace_) {
      s_.diag(at, Diag::conflicting_declaration, name);
      return false;
    }
    if (ds->kind != ast::DeclKind::enum_) continue;
    const sema::EnumRec* old = p_->classes_.find_enum(ds->entity);
    if (!old) continue;
    if (old->scoped != scoped) {
      s_.diag(at, Diag::enum_scope_mismatch, name);
      return false;
    }
    if (old->fixed && !fixed) {
      s_.diag(at, Diag::enum_base_required, name);
      return false;
    }
    if (old->fixed != fixed.has_value() ||
        (fixed && old->underlying && types.canonical(*old->underlying) != types.canonical(*fixed))) {
      s_.diag(at, Diag::enum_base_mismatch, name);
      return false;
    }
    if (definition && (ds->flags & sema::decl_flag::definition)) {
      s_.diag(at, Diag::enum_redefinition, name);
      return false;
    }
  }
  return true;
}

auto ItemAnalysis::enum_declaration(EntityId cls) -> void {
  sema::Types& types = s_.types();
  s_.current_class = cls;
  u32 at = ps_.pos();
  const auto local = p_->local_enums_.find(k_);
  const bool local_definition = local != p_->local_enums_.end();
  const bool definition = it_->kind == ItemKind::enum_def;
  const EntityId replay = q_.replaying_scoped_enum;
  const u32 after_attributes = definition ? after_definition_attributes() : it_->end;
  if (definition && !supported_definition_attributes(after_attributes)) return bad();
  const bool td = cls == EntityId::none && ps_.accept(Tk::kw_typedef);  // `typedef enum … { … } E;`
  if (!ps_.is(Tk::kw_enum)) {
    ps_.unsupported(ps_.pos());
    return bad();
  }
  ps_.bump();
  const bool scoped = ps_.accept(Tk::kw_class) || ps_.accept(Tk::kw_struct);
  DeclAttributes enum_attrs;
  ps_.skip_attributes(&enum_attrs);
  if (enum_attrs.has_any_init_priority()) {
    s_.diag(at, Diag::attributes_not_allowed);
    return bad();
  }
  std::pair<NameId, u32> typedef_name{};
  bool has_typedef_name = false;
  if (td) {
    if (auto n = typedef_name_after_braces()) {
      typedef_name = *n;
      has_typedef_name = true;
    }
  }
  const bool unnamed = !ps_.is(Tk::identifier) && !has_typedef_name;
  NameId name = s_.no_name();
  u32 name_at = at;
  if (ps_.is(Tk::identifier)) {
    name = ps_.name_of(ps_.tok());
    name_at = ps_.pos();
    ps_.bump();
  } else if (has_typedef_name) {
    std::tie(name, name_at) = typedef_name;
  } else {
    if (scoped || !definition || (p_->in_class(k_) && cls == EntityId::none) || td ||
        !(ps_.is(Tk::l_brace) || ps_.is(Tk::colon))) {
      s_.diag(ps_.pos(), Diag::expected_unqualified_id);
      return bad();
    }
  }
  std::optional<QualType> fixed;
  if (replay != EntityId::none) {
    // The class declaration already supplied the fixed underlying type.
    fixed = p_->classes_.find_enum(replay)->underlying;
    ps_.seek(it_->brace_begin);
  } else if (ps_.accept(Tk::colon)) {
    // [dcl.enum]/2: a fixed underlying type, an integral type.
    const auto saved = s_.nested_enum_members_begin;
    if (cls != EntityId::none) s_.nested_enum_members_begin = s_.own.size();
    DeclSpec u = ps_.decl_specifiers();
    s_.nested_enum_members_begin = saved;
    if (!u.ok) return bad();
    if (!types.is_integral(u.type) || u.is_static || u.is_extern || u.is_inline || u.is_typedef ||
        u.is_constexpr || u.is_consteval || u.is_constinit) {
      s_.diag(u.begin, Diag::enum_base_not_integral);
      return bad();
    }
    fixed = sema::Types::unqualified(types.canonical(u.type));
  } else if (scoped) {
    fixed = s_.builtin(sema::Builtin::int_);  // [dcl.enum]/5: int unless given
  }
  if (!definition && !fixed) {
    s_.diag(name_at, Diag::enum_base_required, name);
    return bad();
  }
  if (!ps_.expect(definition ? Tk::l_brace : Tk::semi)) return bad();
  EntityId scope = cls;
  if (local_definition) scope = local->second.block->function;
  else if (scope == EntityId::none) scope = ns_entity();
  EntityId e = EntityId::none;
  auto publish_head = [&] {
    ast::DeclSema sem = class_decl(e, definition);
    sem.kind = ast::DeclKind::enum_;
    sem.type = types.enum_type(e);
    if (local_definition) sem.linkage = ast::Linkage::none;
    if (replay == EntityId::none) {
      decls_.push_back(sem);
      p_->declared(sem, k_);
    }
    if (!unnamed) s_.own.push_back({name, sem});
  };
  if (!unnamed) {
    // A block's names are checked where the block declares them (`Program::define_local_enum`).
    const bool namespace_member = cls == EntityId::none && !local_definition;
    if (namespace_member && !enum_redeclaration_ok(name, name_at, scoped, fixed, definition)) return bad();
    // A member class of the same name ([basic.scope.scope]/4).
    if (cls != EntityId::none && replay == EntityId::none)
      if (auto previous = q_.earlier_member(name, /*type_only=*/true); previous && previous->kind == ast::DeclKind::class_) {
        s_.diag(name_at, Diag::conflicting_declaration, name);
        return bad();
      }
    // [support.dynamic]: the implicit prototypes use this scoped enum with a fixed base.
    // Check its shape on the first written declaration too.
    if (namespace_member && p_->ns_of(k_) == "std" && s_.ins().names.spelling(name) == "align_val_t") {
      if (!scoped) {
        s_.diag(name_at, Diag::enum_scope_mismatch, name);
        return bad();
      }
      if (!fixed || *fixed != types.builtin(s_.world().target.size_type)) {
        s_.diag(name_at, Diag::enum_base_mismatch, name);
        return bad();
      }
    }
    sema::EntityRec entity{.kind = sema::EntityKind::enum_, .name = name, .scope = scope};
    if (local_definition) {
      // Local to its function, one entity per definition ([basic.link]/2, [dcl.enum]).
      entity.linkage = ast::Linkage::none;
      entity.head = ast::mix(ast::seed("ycxx.sema.local-enum"), u64(local->second.ordinal));
    }
    e = replay == EntityId::none ? s_.world().entities.entity(std::move(entity)) : replay;
    QualType t = types.enum_type(e);
    if (namespace_member && alias_clash(name, t)) {
      s_.diag(name_at, Diag::conflicting_declaration, name);
      return bad();
    }
    if (namespace_member && clashes_with_using(name, name_at, ast::DeclKind::enum_, t)) return bad();
    publish_head();
  } else if (ps_.is(Tk::r_brace) && !local_definition) {
    s_.diag(at, Diag::not_supported, Tk::kw_enum);  // an unnamed enumeration with no linkage name
    return bad();
  }
  sema::EnumRec er{scoped, fixed.has_value(), definition, fixed.value_or(s_.builtin(sema::Builtin::int_)), std::nullopt, {}};
  if (!definition) {
    p_->classes_.publish_enum(e, std::move(er));
    return;
  }
  if (scoped && inst_ && replay == EntityId::none && s_.compatibility() != ast::Compatibility::gcc) {
    // [temp.inst]/3–4: class instantiation needs the declaration and fixed type. The list is
    // instantiated when referenced in a context that requires the enumeration's definition.
    er.defined = false;
    p_->classes_.publish_enum(e, std::move(er));
    p_->scoped_enum_definitions_.try_emplace(e, Program::ScopedEnumDefinition{k_});
    // Keep declaration ordinals for any fields written after the closing brace. The empty
    // records need draft sequences from this builder, like the other declarations in the item.
    for (const auto& declaration : s_.ins().seqs.elements(p_->item_sema(k_).value.decls))
      if (declaration.kind == ast::DeclKind::enumerator) decls_.push_back(empty_declaration());
    return enum_declarators(cls, types.enum_type(e), at, td);
  }
  // The enumerator list sees the definition's record as the list grows (#156).
  std::optional<Program::DefiningEnum> defining;
  if (unnamed) s_.defining_unnamed_enum_scope = scope;
  else defining.emplace(p_->defining_enum_, e, er);
  const std::size_t first_enumerator = s_.own.size();
  if (cls != EntityId::none || local_definition) s_.nested_enum_members_begin = first_enumerator;
  auto enumerator_entity = [&](NameId n) {
    return s_.world().entities.entity(
        {.kind = sema::EntityKind::enumerator, .name = n, .linkage = ast::Linkage::none, .scope = e});
  };
  auto no_enum_type = [&](u32 pos) {
    s_.diag(pos, Diag::enum_no_type, unnamed ? s_.world().ins.names.intern("(unnamed enum)") : name);
  };
  // The enumerators: each the previous one's value plus one, or its initializer's, a converted
  // constant expression of the underlying type when it is fixed ([dcl.enum]/5).
  // The template checks the list with dependent values; replay evaluates them ([temp.inst]).
  const bool pattern = cls != EntityId::none && !inst_ && types.is_dependent(types.class_type(cls));
  using sema::Builtin;
  const bool clang = s_.compatibility() == ast::Compatibility::clang;
  constexpr Builtin promotions[] = {Builtin::int_, Builtin::unsigned_int, Builtin::long_, Builtin::unsigned_long,
                                    Builtin::long_long, Builtin::unsigned_long_long,
                                    Builtin::int128, Builtin::unsigned_int128};
  std::optional<EnumValue> next = EnumValue{};
  bool increment_overflow = false;
  // Before the closing brace an enumerator has its initializer's type, or the previous one's,
  // or the fixed underlying type ([dcl.enum]/5); its value is kept until the type is chosen.
  QualType prev_type = fixed.value_or(s_.builtin(sema::Builtin::int_));
  const auto initializer_type = [&](QualType t) {
    if (!types.is_enum(t)) return sema::Types::unqualified(t);
    return s_.deferred_enum_layout(t) ? s_.builtin(sema::Builtin::dependent) : s_.underlying_of(t);
  };
  std::set<NameId> enumerator_names;
  std::vector<std::optional<EnumValue>> values;
  while (!ps_.is(Tk::r_brace) && !ps_.at_end()) {
    if (!ps_.is(Tk::identifier)) {
      s_.diag(ps_.pos(), Diag::expected_unqualified_id);
      break;
    }
    NameId en = ps_.name_of(ps_.tok());
    u32 en_at = ps_.pos();
    ps_.bump();
    DeclAttributes enumerator_attrs;
    ps_.skip_attributes(&enumerator_attrs);  // an enumerator's attribute-specifier-seq ([dcl.enum]/1)
    if (enumerator_attrs.has_any_init_priority())
      s_.diag(en_at, Diag::attributes_not_allowed);
    auto value = next;
    if (ps_.accept(Tk::equal)) {
      Ex x = ps_.constant_expression();
      Ex v = s_.promote(x);
      if (pattern && s_.dependent(v) &&
          (types.is_dependent(v.type()) || types.is_integral(v.type()) || s_.is_unscoped_enum(v.type()))) {
        value.reset();
        if (!fixed) prev_type = initializer_type(x.type());
      } else {
        auto c = v.ok() ? sema::Evaluator(s_, q_).evaluate(v).value : std::nullopt;
        if (!c || s_.world().values.rec(*c).kind != sema::ValueKind::integer || !types.is_integral(v.type())) {
          if (x.ok()) s_.diag(x.begin, Diag::bound_not_constant);
          // A nested enum instantiation can diagnose the error outside this item's result.
          if (replay != EntityId::none) return;
          if (unnamed && inst_) return bad();
        } else {
          const auto sh = sema::shape(s_.world().target, *types.builtin_of(v.type()));
          const auto bits = ast::int_bits(s_.ins(), *c);
          value = EnumValue{bits, sh.is_signed && ast::is_negative(bits)};
          if (fixed) {
            Ex lit = s_.literal(v.type(), *c, ast::ValueCategory::prvalue, x.begin, x.end);
            if (s_.narrows(lit, *fixed)) s_.diag(x.begin, Diag::narrowing, v.type(), *fixed);
          } else {
            prev_type = initializer_type(x.type());
          }
        }
      }
    } else if (increment_overflow) {
      no_enum_type(en_at);  // [dcl.enum]/5: the increment exceeds even the widest supported integer.
    } else if (!value) {
      if (!fixed) prev_type = s_.builtin(sema::Builtin::dependent);
    } else if (!values.empty()) {
      // An incremented value outside the previous type widens to an integral type that holds it.
      if (!fixed && !holds(prev_type, *value)) {
        const auto candidates = std::span(promotions).first(clang ? 6 : std::size(promotions));
        const auto next_type = std::ranges::find_if(candidates, [&](Builtin b) { return holds(s_.builtin(b), *value); });
        if (next_type != candidates.end()) {
          prev_type = s_.builtin(*next_type);
        } else if (clang && value->bits == ast::Bits128{0, 1}) {
          const auto written = s_.world().values.integer(s_.builtin(Builtin::unsigned_int128), value->bits);
          s_.diag(en_at, Diag::enum_increment_truncation, written);
          value = EnumValue{};
        } else {
          no_enum_type(en_at);
        }
      }
      if (fixed && !holds(*fixed, *value)) {
        const auto written = s_.builtin(value->negative ? Builtin::int128 : Builtin::unsigned_int128);
        s_.diag(en_at, Diag::narrowing, written, *fixed);
      }
    }
    // Increment a mathematical integer represented in up to 128 bits.
    next.reset();
    increment_overflow = false;
    if (value) {
      const auto added = ast::wide::add(value->bits, {1, 0});
      increment_overflow = !value->negative && ast::wide::is_zero(added);
      if (!increment_overflow) next = EnumValue{added, value->negative && !ast::wide::is_zero(added)};
    }
    if (!enumerator_names.insert(en).second)
      s_.diag(en_at, Diag::conflicting_declaration, en);  // [dcl.enum]/2: unique within the list
    // [basic.scope.scope]: an unscoped enumerator is declared in the enclosing scope.
    if (!scoped && cls != EntityId::none) {
      const auto previous = q_.earlier_member(en);
      if (s_.world().entities.rec(cls).name == en || (previous && previous->kind != ast::DeclKind::enum_))
        s_.diag(en_at, Diag::conflicting_declaration, en);
    } else if (!scoped && !local_definition) {
      const std::string_view spelling = s_.world().ins.names.spelling(en);
      for (DeclId p : p_->declared_in(spelling, p_->ns_of(k_), k_, false, /*inhabit=*/true))
        if (auto ds = p_->decl_sema(p); ds && ds->entity != EntityId::none && ds->kind != ast::DeclKind::class_ &&
                                        ds->kind != ast::DeclKind::enum_) {
          s_.diag(en_at, Diag::conflicting_declaration, en);
          break;
        }
    }
    const EntityId x = unnamed ? EntityId::none : enumerator_entity(en);
    const ConstId c = value ? s_.world().values.integer(prev_type, value->bits) : ConstId::none;
    if (!unnamed) {
      if (!value) p_->value_dependent_member(x);
      else if (!pattern) p_->set_constant(x, c, k_);
    }
    er.enumerators.push_back({en, x, ConstId::none});
    values.push_back(value);
    ast::DeclSema xs = class_decl(e, true);
    xs.kind = ast::DeclKind::enumerator;
    xs.entity = x;
    xs.type = prev_type;  // inside the list
    s_.own.push_back({en, xs, unnamed || pattern ? c : ConstId::none});
    if (!ps_.accept(Tk::comma)) {
      // [dcl.enum]/1: the enumerator-list is comma-separated.
      if (!ps_.is(Tk::r_brace) && !ps_.at_end()) s_.diag(ps_.pos(), Diag::expected_token, Tk::comma);
      break;
    }
  }
  s_.nested_enum_members_begin.reset();
  // [dcl.enum]/7: without a fixed type, the type holds every value, and is no larger than int
  // unless a value fits neither int nor unsigned int; which one is the implementation's. As the
  // Itanium C++ ABI compilers choose (#220): with no negative value, the first of `unsigned int`,
  // `unsigned long`, `unsigned long long` that holds every value; else the first of `int`, `long`,
  // `long long`. An empty enumeration has the values of `unsigned int`.
  const bool has_dependent_value = std::ranges::any_of(values, [](const auto& value) { return !value; });
  if (!fixed && has_dependent_value) {
    er.underlying.reset();
  } else if (!fixed) {
    const bool negative = std::ranges::any_of(values, [](const auto& v) { return v->negative; });
    const auto all_fit = [&](Builtin type) {
      return std::ranges::all_of(values, [&](const auto& v) { return holds(s_.builtin(type), *v); });
    };
    const Builtin ordinary[] = {negative ? Builtin::int_ : Builtin::unsigned_int,
                                negative ? Builtin::long_ : Builtin::unsigned_long,
                                negative ? Builtin::long_long : Builtin::unsigned_long_long};
    const auto underlying = std::ranges::find_if(ordinary, all_fit);
    if (underlying != std::end(ordinary)) {
      er.underlying = s_.builtin(*underlying);
    } else if (clang) {
      s_.diag(name_at, Diag::enum_range_truncation);
      er.underlying = s_.builtin(negative ? Builtin::long_long : Builtin::unsigned_long_long);
    } else {
      const Builtin extended = negative ? Builtin::int128 : Builtin::unsigned_int128;
      if (!all_fit(extended)) no_enum_type(name_at);
      er.underlying = s_.builtin(extended);
    }
    // [conv.prom]/3: use the first standard type that holds the range, then the
    // smallest suitable extended type, preferring a signed type of the same rank.
    const auto candidates = std::span(promotions).first(clang ? 6 : std::size(promotions));
    const auto promotion = std::ranges::find_if(candidates, all_fit);
    if (promotion != candidates.end()) er.promotion = s_.builtin(*promotion);
    else er.promotion = clang ? s_.builtin(Builtin::long_long) : *er.underlying;
  }
  if (unnamed) {
    if ((!local_definition && er.enumerators.empty()) || !ps_.expect(Tk::r_brace)) return bad();
    s_.defining_unnamed_enum_scope.reset();
    if (inst_ && s_.has_error_since(0)) return bad();
    // [dcl.enum]/12: the first enumerator and underlying type are the enum's linkage name.
    // An enum with dependent values and no fixed base has no underlying type until replay.
    const QualType identity_type = er.underlying ? types.canonical(*er.underlying) : s_.builtin(sema::Builtin::dependent);
    sema::EntityRec entity{.kind = sema::EntityKind::enum_, .name = name, .type = identity_type, .scope = scope};
    if (!er.enumerators.empty()) entity.enum_linkage_name = er.enumerators.front().name;
    if (local_definition) {
      entity.linkage = ast::Linkage::none;
      entity.head = ast::mix(ast::seed("ycxx.sema.local-enum"), u64(local->second.ordinal));
    }
    e = s_.world().entities.entity(std::move(entity));
    publish_head();
  } else {
    defining.reset();
  }
  if (replay != EntityId::none && s_.has_error_since(0)) return;
  // Past the closing brace an enumerator has the enumeration's type ([dcl.enum]/5), in the
  // declarators that follow too.
  const QualType t = types.enum_type(e);
  for (std::size_t i = 0; i < er.enumerators.size(); ++i) {
    sema::EnumeratorRec& xr = er.enumerators[i];
    if (unnamed) xr.entity = enumerator_entity(xr.name);
    if (values[i] && er.underlying) {
      xr.value = s_.world().values.integer(*er.underlying, values[i]->bits);
      p_->set_constant(xr.entity, xr.value, local_definition ? it_->local_owner : k_);
    } else {
      p_->value_dependent_member(xr.entity);
    }
    sema::Sema::OwnDecl& own = s_.own[first_enumerator + i];
    own.sema.entity = xr.entity;
    own.sema.type = t;
    own.enum_initializer = ConstId::none;
    if (replay == EntityId::none) decls_.push_back(own.sema);
  }
  p_->classes_.publish_enum(e, std::move(er));
  if (replay != EntityId::none || local_definition) return;
  // The scoped names were visible while parsing the enumerator list only.
  if (scoped) s_.own.resize(first_enumerator);
  enum_declarators(cls, t, at, td);
}

auto Program::define_local_enum(u32 owner, u32 index, sema::Sema& s, u32 at)
    -> std::optional<Parser::LocalType> {
  const auto& all_items = items_->items;
  const auto& members = all_items[owner].members;
  const auto found = std::ranges::find_if(members, [&](u32 m) {
    return all_items[m].kind == ItemKind::enum_def && all_items[m].local_owner == owner && all_items[m].begin == index;
  });
  if (found == members.end()) return std::nullopt;
  const u32 item = *found;
  const items::Item& it = all_items[item];
  Parser::LocalType out{std::nullopt, it.end};
  const EntityId function = s.local_scope();
  if (function == EntityId::none || !s.template_scopes.empty() || s.in_pattern()) {
    s.diag(at, Diag::not_supported, Tk::kw_enum);
    return out;
  }
  if (!local_enums_.contains(item)) {
    const u32 ordinal = u32(std::ranges::count_if(local_enums_, [&](const auto& entry) {
      return entry.second.block->function == function;
    }));
    local_enums_.emplace(item, LocalEnum{std::make_shared<const sema::OuterBlock>(s.outer_block_here()), ordinal});
  }
  const auto& head = item_sema(item);
  if (!sema::no_errors(head.diags) || w_->ins.seqs.size(head.value.decls) == 0) return out;
  const auto& declaration = w_->ins.seqs.at(head.value.decls, 0);
  const auto* enumeration = classes_.find_enum(declaration.entity);
  if (!enumeration) return out;
  // A named enumeration's name is a tag in the block ([basic.scope.block], [dcl.enum]/2).
  if (const NameId name = w_->entities.rec(declaration.entity).name; name != s.no_name()) {
    const u32 key_tokens = enumeration->scoped ? 2 : 1;  // `enum` or `enum class`
    s.local_class_tag(name, declaration.type, at + key_tokens);
  }
  // A scoped enumeration's enumerators are in its own scope ([basic.scope.enum]).
  if (!enumeration->scoped) {
    for (const auto& enumerator : enumeration->enumerators) {
      const std::string_view spelling = w_->ins.names.spelling(enumerator.name);
      const auto name = std::ranges::find(it.names, spelling, &items::DeclName::name);
      s.check_local_enumerator(enumerator.name, name == it.names.end() ? at : at + name->offset);
    }
    s.introduce_local_enum(declaration.entity);
  }
  out.type = declaration.type;
  return out;
}

auto ItemAnalysis::enum_declarators(EntityId cls, QualType t, u32 at, bool td) -> void {
  ps_.seek(it_->brace_end);
  DeclAttributes trailing_enum_attrs;
  ps_.skip_attributes(&trailing_enum_attrs, Parser::attr_gnu, nullptr, false, Parser::attr_gnu);
  if (trailing_enum_attrs.has_any_init_priority()) {
    s_.diag(at, Diag::attributes_not_allowed);
    return bad();
  }
  if (ps_.accept(Tk::semi)) return;
  // The item ended at the brace: the `;` is missing, and the definition stands
  // ([class.pre]/1, [dcl.enum]/1).
  if (ps_.at_end()) {
    ps_.expect(Tk::semi);
    return;
  }
  DeclSpec spec;
  spec.begin = at;
  spec.type = t;
  spec.has_type = true;
  spec.is_typedef = td;
  if (cls != EntityId::none) {
    return member_declarators(spec, class_decl(cls, true), /*fields_only=*/true);
  }
  do {
    parse::Declarator d = ps_.declarator(spec.type, false, spec.is_typedef);
    if (!d.ok || !d.named || !declare(spec, d, LangLinkage::cxx, false, false)) {
      bad();
      ps_.skip_to_semi();
      return;
    }
  } while (ps_.accept(Tk::comma));
  if (!ps_.expect(Tk::semi)) bad();
}

auto ItemAnalysis::member_declaration() -> void {
  EntityId ce = inst_ ? inst_->spec : p_->class_entity(it_->parent);
  if (ce == EntityId::none) return bad();
  ast::DeclSema c = class_decl(ce, true);
  s_.current_class = ce;  // names in a member declaration are looked up in the class first
  if (ps_.accept(Tk::semi)) return;
  if (ps_.is(Tk::kw_static_assert)) {
    const sema::Sema::ClassPrefixScope prefix(s_, ce);
    const std::size_t before = p_->end_diags_.size();
    static_assert_declaration();
    if (q_.observed_type_trait_failure || q_.observed_variable_instantiation_failure ||
        q_.observed_enum_definition_failure ||
        !sema::no_errors(std::span(p_->end_diags_).subspan(before)))
      tree_ = NodeId::none;
    return;
  }
  // An access-specifier missing its `:` ([class.access.spec]/1).
  if ((ps_.is(Tk::kw_public) || ps_.is(Tk::kw_protected) || ps_.is(Tk::kw_private)) && ps_.kind(1) != Tk::colon) {
    ps_.bump();
    ps_.expect(Tk::colon);
    return bad();
  }
  // A constructor or destructor ([class.ctor], [class.dtor]): the class's name, or `~` and it,
  // then a parameter list.
  NameId cname = p_->world().entities.rec(ce).name;
  // A member alias-declaration ([class.mem], [dcl.typedef]/2): a type nested in the class.
  if (ps_.is(Tk::kw_using) && ps_.kind(1) == Tk::identifier && ps_.kind(ps_.past_attributes(2)) == Tk::equal) {
    ps_.bump();
    NameId n = ps_.name_of(ps_.tok());
    u32 at = ps_.pos();
    ps_.bump();
    DeclAttributes alias_attrs;
    ps_.skip_attributes(&alias_attrs);
    if (alias_attrs.has_any_init_priority()) {
      s_.diag(at, Diag::attributes_not_allowed);
      return bad();
    }
    ps_.bump();
    ps_.member_alias_type = true;
    ps_.replayed_member_alias_type = !s_.template_scopes.empty();
    auto t = ps_.type_id();
    ps_.replayed_member_alias_type = false;
    ps_.member_alias_type = false;
    if (!t || !member_alias(c, n, at, *t)) return bad();
    if (!ps_.expect(Tk::semi)) bad();
    return;
  }
  // A using-enum-declaration ([enum.udecl]): the enumeration's enumerators are members of the class.
  if (ps_.is(Tk::kw_using) && ps_.kind(1) == Tk::kw_enum) {
    ps_.bump();
    ps_.bump();
    const u32 at = ps_.pos();
    std::optional<NameId> name;
    std::optional<QualType> t;
    if (ps_.is(Tk::identifier) && ps_.kind(1) == Tk::semi) {
      name = ps_.name_of(ps_.tok());
      t = s_.using_enum_type(*name);
      if (!t) s_.diag(at, Diag::not_a_type, *name);
      ps_.bump();
    } else {
      t = ps_.type_id();
    }
    if (!t) return bad();
    // [enum.udecl]/1: a non-dependent type, so not `T::E` nor a member of the current instantiation.
    const auto current_instantiation_member = [&] {
      if (inst_ || s_.template_scopes.empty() || !s_.types().is_enum(*t)) return false;
      for (EntityId e = s_.world().entities.rec(s_.types().enum_of(*t)).scope; e != EntityId::none;
           e = s_.world().entities.rec(e).scope)
        if (e == ce) return true;
      return false;
    };
    if (s_.types().is_dependent(*t) || current_instantiation_member()) {
      s_.diag(at, Diag::using_enum_dependent, *t);
      return bad();
    }
    const auto enumeration = s_.using_enum_target(*t, at, name);
    if (!enumeration) return bad();
    p_->member_using_enums_[{k_, std::to_underlying(ce)}] = *enumeration;
    if (!ps_.expect(Tk::semi)) bad();
    return;
  }
  // A using-declaration ([namespace.udecl]) naming members of a base class.
  if (ps_.is(Tk::kw_using) && ps_.kind(1) != Tk::kw_namespace && ps_.kind(1) != Tk::kw_enum) {
    ps_.bump();
    u32 declarator = 0;
    const auto fail = [&] {
      bad();
      ps_.skip_to_semi();
    };
    do {
      // A using-declarator followed by `...` is a pack expansion ([namespace.udecl]/1,
      // [temp.variadic]/5): `using Bs::f...;` declares one using-declarator for each element.
      // The definition records its packs; a specialization reads it once for each element, with
      // the packs bound to that element, as a mem-initializer's expansion is read.
      const u32 begin = ps_.pos();
      const u32 start = ps_.index();
      if (const sema::Expansion* x = s_.expansion_at(begin)) {
        const sema::Expansion e = *x;
        const std::size_t before = s_.diag_count();
        if (const auto n = s_.expansion_length(e, begin)) {
          for (std::size_t i = 0; i < *n; ++i) {
            ps_.seek(start);
            s_.begin_pattern();
            s_.push_frame(e.packs, u32(i));
            const bool ok = member_using_declarator(c, ce, declarator);
            s_.pop_frame();
            s_.end_element(e.packs);
            if (!ok) return fail();
          }
          ps_.seek(start + (e.end - begin));
          if (!ps_.expect(Tk::ellipsis)) return fail();
          ++declarator;
          continue;
        }
        if (s_.diag_count() != before) return fail();  // packs of different lengths, diagnosed
      }
      s_.begin_pattern();
      const bool ok = member_using_declarator(c, ce, declarator++);
      const u32 ellipsis = ps_.pos();
      const bool expanded = ok && ps_.is(Tk::ellipsis);
      const auto packs = s_.end_pattern(expanded, begin, ellipsis);
      if (!ok) return fail();
      if (expanded) {
        ps_.bump();
        if (packs.empty()) {
          s_.diag(ellipsis, Diag::expansion_without_pack);
          return fail();
        }
      }
    } while (ps_.accept(Tk::comma));
    if (!ps_.expect(Tk::semi)) bad();
    return;
  }
  if (ps_.is(Tk::kw_friend) || std::ranges::any_of(it_->names, [](const items::DeclName& n) {
        return (n.flags & items::name_flag::friend_) != 0;
      }))
    return friend_declaration();
  // A member template ([temp.mem]): its head one level inside the class's.
  if (ps_.is(Tk::kw_template)) {
    if (ps_.kind(1) != Tk::less) {
      s_.diag(ps_.pos(), Diag::not_supported, Tk::kw_template);  // an explicit instantiation (#315)
      return bad();
    }
    if (!ps_.template_head(u16(p_->enclosing_heads(k_).size()))) return bad();
    // [temp.local]/6: a member template's parameter does not take the class template's names.
    for (std::size_t h = 0; h + 1 < s_.template_scopes.size(); ++h)
      for (const ast::TemplateParamSema& outer : s_.template_scopes[h])
        for (const ast::TemplateParamSema& own : s_.template_scopes.back())
          if (own.name == outer.name && own.name != s_.no_name()) {
            s_.diag(0, Diag::redeclared_local, own.name);
            return bad();
          }
    head_requires_clause();
    member_template_ = true;
    // `template<…> using N = type-id;`: a member alias template ([temp.alias], [temp.mem]).
    if (ps_.is(Tk::kw_using) && ps_.kind(1) == Tk::identifier && ps_.kind(ps_.past_attributes(2)) == Tk::equal) {
      ps_.bump();
      NameId n = ps_.name_of(ps_.tok());
      u32 at = ps_.pos();
      ps_.bump();
      DeclAttributes alias_attrs;
      ps_.skip_attributes(&alias_attrs);
      if (alias_attrs.has_any_init_priority()) {
        s_.diag(at, Diag::attributes_not_allowed);
        return bad();
      }
      ps_.bump();
      const u32 begin = ps_.pos();
      ps_.member_alias_type = true;
      ps_.replayed_member_alias_type = true;
      auto t = [&] {
        const Parser::GccSignatureScope spelling{ps_};
        return ps_.type_id();
      }();
      ps_.replayed_member_alias_type = false;
      ps_.member_alias_type = false;
      if (!t || !member_alias(c, n, at, *t, /*alias_template=*/true)) return bad();
      if (!s_.templates().structural_operand(*t)) {
        sema::AliasCallPattern pattern;
        pattern.kind = sema::AliasCallPattern::Kind::unrepresented;
        p_->alias_call_patterns_.emplace(decls_.back().entity, Program::AliasCallPattern{k_, begin, ps_.pos(), pattern});
      }
      if (!ps_.expect(Tk::semi)) bad();
      return;
    }
  }
  // A member deduction-guide for a member class template ([temp.deduct.guide]/3) declares no
  // member. Deduction through a qualified template-name does not read it yet (#1706).
  if (!it_->deduction_guide.empty()) {
    ps_.skip_to_semi();
    return;
  }
  const bool class_name_only = Parser::is_class_key(ps_.kind()) &&
                               ps_.kind(ps_.past_attributes(1)) == Tk::identifier &&
                               ps_.kind(ps_.past_attributes(1) + 1) == Tk::semi;
  // `template<…> class-key identifier ;` declares a member class template ([temp.mem]/1).
  if (member_template_ && class_name_only && p_->local_class_item(k_) == items::none)
    return member_class_template_declaration(ce);
  // `class-key identifier ;` declares a member class ([class.nest], [dcl.type.elab]/3).
  if (!member_template_ && Parser::is_class_key(ps_.kind()) &&
      ps_.kind(ps_.past_attributes(1)) == Tk::identifier && ps_.kind(ps_.past_attributes(1) + 1) == Tk::semi)
    return member_class_declaration(ce);
  // Defaults wait for the complete class ([class.mem.general]): an ordinary class's (including its
  // member templates', #1607), and a class template's, in its definition and in each specialization,
  // which instantiates them when a call uses them ([temp.inst]/12). A local class's in a templated
  // function bind at once.
  if (s_.template_scopes.empty() ? !inst_ : p_->local_class_item(k_) == items::none)
    ps_.member_template_name = [this](NameId name, EntityId target) -> std::optional<bool> {
      std::string_view spelling = p_->world().ins.names.spelling(name);
      for (u32 cls_item = it_->parent;
           cls_item != items::none && p_->items().items[cls_item].kind == ItemKind::class_def;
           cls_item = p_->items().items[cls_item].parent) {
        if (target != EntityId::none) {
          const EntityId e = (inst_ && cls_item == it_->parent) ? inst_->spec : p_->class_entity(cls_item);
          if (e != target && p_->world().entities.rec(target).templ != e) continue;
        }
        bool found = false;
        const auto scope_ns = p_->ns_of(cls_item);
        p_->ask(Program::Probe::class_members, spelling, scope_ns);
        for (auto [item, ordinal] : p_->named(spelling)) {
          if (!Program::passes(*p_->ix_, Program::Probe::class_members, scope_ns, item, ordinal)) continue;
          const auto& member = p_->items().items[item];
          if (member.parent != cls_item) continue;
          const auto& n = member.names[ordinal];
          if (n.member_elaborated_candidate || (n.flags & (items::name_flag::friend_ | items::name_flag::specialization))) continue;
          if (n.flags & items::name_flag::template_) return true;
          found = true;
        }
        if (found) return false;
        if (target != EntityId::none) return std::nullopt;
      }
      return std::nullopt;
    };
  const u32 ctor_at = constructor_start();
  const bool ctor = ps_.kind(ctor_at) == Tk::identifier && ps_.kind(ctor_at + 1) == Tk::l_paren &&
                    ps_.name_of(ps_.tok(ctor_at)) == cname && (ctor_at == 0 || ps_.params_ahead(ctor_at + 1));
  const bool dtor = ps_.kind(ctor_at) == Tk::tilde && ps_.kind(ctor_at + 1) == Tk::identifier &&
                    ps_.name_of(ps_.tok(ctor_at + 1)) == cname;
  if (ctor || dtor) {
    std::optional<u32> virtual_at;
    std::optional<u32> explicit_at;
    parse::Parser::ExplicitSpec explicit_spec{false};
    DeclAttributes ctor_attrs;
    auto flags = constructor_flags(ctor_at, dtor, dtor ? &virtual_at : nullptr, ctor ? &explicit_at : nullptr,
                                   ctor ? &explicit_spec : nullptr, &ctor_attrs);
    if (!flags) return bad();
    return special_member(c, ctor, *flags, virtual_at, explicit_spec, ctor_attrs);
  }
  std::vector<ast::AnnotationSema> annotations;
  DeclAttributes leading_attributes;
  const u32 attrs_at = ps_.pos();
  if (ps_.is(Tk::l_square) && ps_.kind(1) == Tk::l_square) {
    if (!ps_.balanced_attributes()) return bad();  // [class.mem.general]
  }
  const int leading_attr_kinds =
      ps_.skip_attributes(&leading_attributes, Parser::attr_std | Parser::attr_gnu, &annotations);
  // [class.access.spec]: an access label has no attribute-specifier-seq.
  if ((leading_attr_kinds & Parser::attr_std) &&
      (ps_.is(Tk::kw_public) || ps_.is(Tk::kw_protected) || ps_.is(Tk::kw_private))) {
    s_.diag(attrs_at, Diag::attributes_not_allowed);
    return bad();
  }
  std::optional<Program::ClassAlignment> alignment;
  if (ps_.is(Tk::kw_alignas)) {
    alignment = read_alignment(annotations, /*field=*/true);
    if (!alignment) return bad();
  }
  const bool bare_explicit = ps_.is(Tk::kw_explicit) && ps_.kind(1) != Tk::l_paren;
  if (!bare_explicit && !ps_.conversion_id_ahead() &&
      !Parser::starts_decl_specifier(ps_.kind()) && !ps_.starts_declaration(/*statement=*/false, /*member=*/true)) {
    s_.diag(ps_.pos(), lex::is_keyword(ps_.kind()) || ps_.is(Tk::l_square) || ps_.is(Tk::coloncolon) || ps_.is(Tk::tilde)
                           ? Diag::not_supported
                           : Diag::expected_declaration,
            ps_.kind());
    return bad();
  }
  // The elaborated name can introduce a namespace class only at this decl-specifier.
  std::optional<ast::DeclSema> introduced;
  const items::DeclName* candidate = !it_->names.empty() && it_->names.back().member_elaborated_candidate
                                         ? &it_->names.back() : nullptr;
  auto declare_class = std::move(ps_.declare_class);
  if (candidate && p_->namespace_class_friend(k_) && !member_template_ && !inst_) {
    ps_.declare_class = [&](NameId name, Tk key, u32 at) -> std::optional<QualType> {
      if (at != candidate->offset) return declare_class ? declare_class(name, key, at) : std::nullopt;
      std::optional<ast::DeclSema> visible_type;
      for (DeclId id : p_->visible_decls(candidate->name, k_, false, p_->ns_of(k_), {}, Program::LookupNames::types)) {
        auto d = p_->decl_sema(id);
        if (!d) continue;
        if (visible_type && visible_type->entity != d->entity) {
          s_.diag(at, Diag::ambiguous_name, name);
          return std::nullopt;
        }
        visible_type = *d;
      }
      if (visible_type) {
        if (visible_type->kind != ast::DeclKind::class_ || (visible_type->flags & sema::decl_flag::template_)) {
          s_.diag(at, Diag::conflicting_declaration, name);
          return std::nullopt;
        }
        if (!record_class_key(visible_type->entity, key, at)) return std::nullopt;
        return visible_type->type;
      }
      for (DeclId id : p_->declared_in(candidate->name, p_->ns_of(k_), k_, false, /*inhabit=*/true)) {
        auto d = p_->decl_sema(id);
        if (d && d->kind == ast::DeclKind::namespace_) {
          s_.diag(at, Diag::conflicting_declaration, name);
          return std::nullopt;
        }
      }
      EntityId entity = class_entity(name);
      introduced = class_decl(entity, false);
      s_.member_introduction = sema::Sema::MemberIntroduction{name, *introduced, key == Tk::kw_union};
      return introduced->type;
    };
  }
  DeclSpec spec = [&] {
    const Parser::GccSignatureScope spelling{ps_, member_template_};
    ps_.leading_return_constraint_ = true;
    return ps_.decl_specifiers(/*in_type_id=*/false, nullptr, /*allow_conversion_id=*/true, /*class_member=*/true);
  }();
  leading_attributes.merge(spec.attributes);
  spec.attributes = std::move(leading_attributes);
  spec.annotations = std::move(annotations);
  ps_.declare_class = std::move(declare_class);
  auto commit_introduction = [&] {
    if (introduced && decls_.size() == candidate->ordinal && out_.diags.empty() &&
        record_class_key(introduced->entity, spec.class_key, spec.class_at)) {
      decls_.push_back(*introduced);
      p_->declared(*introduced, k_);
    }
  };
  if (spec.is_extern || spec.is_constinit) {
    s_.diag(spec.begin, Diag::not_supported, spec.is_extern ? Tk::kw_extern : Tk::kw_constinit);
    return bad();
  }
  if (spec.ok && spec.elaborated && !ps_.is(Tk::semi) &&
      (!s_.types().is_class(spec.type) || s_.is_union_type(spec.type) != (spec.class_key == Tk::kw_union))) {
    s_.diag(spec.class_at, Diag::conflicting_declaration, spec.class_name);
    return bad();
  }
  if (!spec.ok) return bad();
  if (spec.elaborated && ps_.is(Tk::semi)) {
    s_.diag(spec.begin, Diag::not_supported, Tk::kw_struct);  // a member class declaration
    return bad();
  }
  // A member typedef ([class.mem], [dcl.typedef]): each declarator a type nested in the class.
  if (spec.is_typedef) {
    if (spec.explicit_at) {
      s_.diag(*spec.explicit_at, Diag::explicit_placement);
      return bad();
    }
    if (alignment) {
      s_.diag(alignment->at, Diag::attributes_not_allowed);
      return bad();
    }
    if (spec.mutable_at) {
      s_.diag(*spec.mutable_at, Diag::mutable_placement);
      return bad();
    }
    do {
      parse::Declarator d = ps_.declarator(spec.type, false, true);
      if (!d.ok || !d.named || d.qualified) return bad();
      if (spec.attributes.has_any_init_priority() || d.attributes.has_any_init_priority()) {
        s_.diag(d.name_at, Diag::attributes_not_allowed);
        return bad();
      }
      if (!member_alias(c, d.name, d.name_at, d.type)) return bad();
    } while (ps_.accept(Tk::comma));
    if (ps_.expect(Tk::semi)) commit_introduction();
    else bad();
    return;
  }
  if (s_.compatibility() == ast::Compatibility::clang && spec.is_static && spec.written_type_template_id &&
      (!s_.template_scopes.empty() || p_->items().items[it_->parent].specialization))
    p_->static_template_id_items_.insert(k_);
  member_declarators(spec, c, /*fields_only=*/false, alignment);
  commit_introduction();
}

auto ItemAnalysis::member_declarators(const DeclSpec& spec, const ast::DeclSema& c, bool fields_only, const std::optional<Program::ClassAlignment>& alignment) -> void {
  sema::Types& types = s_.types();
  const std::span<const std::pair<u32, u32>> applied = alignment ? std::span(alignment->specifiers)
                                                                : std::span<const std::pair<u32, u32>>{};
  if (alignment) p_->field_alignment_specifiers_.try_emplace(k_, alignment->specifiers);
  const bool shared_overlap = layout_attribute(p_->region(), it_->begin, ps_.index(),
                                               LayoutAttributes::leading_affecting_layout, applied, "no_unique_address");
  if (!inst_) p_->unnamed_bit_fields_.erase(k_);
  do {
    const bool conversion = ps_.conversion_id_ahead();
    if (spec.explicit_at) {
      if (!conversion) {
        s_.diag(*spec.explicit_at, Diag::explicit_placement);
        return bad();
      }
      if (member_template_) {  // explicit conversion function templates (#1723)
        s_.diag(*spec.explicit_at, Diag::not_supported, Tk::kw_explicit);
        return bad();
      }
    }
    if (conversion && spec.has_type) {
      s_.diag(spec.begin, Diag::conversion_decl_type);
      return bad();
    }
    if (!conversion && !spec.has_type) {
      s_.diag(ps_.pos(), Diag::missing_type_specifier);
      return bad();
    }
    // `T : width` declares an unnamed bit-field ([class.bit]/2), which is not a member.
    if (!conversion && ps_.is(Tk::colon)) {
      if (alignment) {
        s_.diag(alignment->at, Diag::attributes_not_allowed);
        return bad();
      }
      if (fields_only || !unnamed_bit_field(spec, c.entity)) return bad();
      continue;
    }
    using enum Parser::NamedExceptionSpec;
    auto exception = class_member;
    if (p_->defaulted_body(k_)) exception = defaulted_assignment;
    else if (member_template_) exception = member_template;
    else if (!inst_ && s_.template_scopes.empty()) exception = deferred_class_member;
    auto array_bounds = Parser::MemberArrayBounds::none;
    // A static data member's bound too (`<mdspan>`'s `__statics[sizeof...(E) + 1]`, #209).
    if (!member_template_ && !conversion && s_.templated())
      array_bounds = p_->named_nested_class(it_->parent) ? Parser::MemberArrayBounds::nested_layout
                                                       : Parser::MemberArrayBounds::sizeof_type;
    parse::Declarator d;
    const bool own_head = member_template_;
    const bool abbreviated = abbreviated_declarator(own_head, [&] {
      const Parser::GccSignatureScope spelling{ps_, member_template_};
      const auto saved_object =
          std::exchange(ps_.member_object_class, spec.is_static ? std::nullopt : std::optional(ast::without_cv(c.type)));
      const bool saved_static = std::exchange(ps_.static_member_declarator, spec.is_static);
      auto result = ps_.declarator(spec.type, /*abstract=*/false, /*typedef_=*/false, conversion, exception,
                                   /*defer_ref_check=*/true, /*reject_parameter_defaults=*/false, array_bounds);
      ps_.static_member_declarator = saved_static;
      ps_.member_object_class = saved_object;
      return result;
    }, d);
    // An abbreviated member function template ([dcl.fct]/22, [temp.mem]): one declarator, a
    // function's, neither virtual nor a conversion function.
    if (abbreviated && d.ok) {
      if (!d.function || spec.virtual_at || conversion) {  // [temp.mem]/4, [class.conv.fct]/1
        s_.diag(d.name_at, Diag::auto_not_allowed);
        return bad();
      }
      if (ps_.is(Tk::comma)) {  // later declarators, not templates themselves (#286)
        s_.diag(ps_.pos(), Diag::not_supported, Tk::kw_auto);
        return bad();
      }
      if (p_->local_class_item(k_) != items::none) {  // [temp.mem]/2
        s_.diag(d.name_at, Diag::local_class_member_template);
        return bad();
      }
      member_template_ = true;
    }
    if (d.ok && d.function && member_template_ && s_.compatibility() == ast::Compatibility::gcc)
      d.type = ps_.retain_gcc_signature_transforms(d.type);
    if (!d.ok || !d.named || !ps_.leading_return_constraint_ok(spec, d.type)) return bad();
    if (conversion && !d.function) {
      s_.diag(d.name_at, Diag::conversion_parameters);
      return bad();
    }
    if (literal_operator_named(d.name)) {
      s_.diag(d.name_at, Diag::literal_operator_scope);
      return bad();
    }
    // [class.free]/1, /3: implicitly static.
    const bool allocation = sema::is_allocation_name(s_.ins().names.spelling(d.name));
    if (allocation && !member_allocation_ok(spec, d, s_.ins().names.spelling(d.name))) return bad();
    DeclSpec static_spec;
    if (allocation) {
      static_spec = spec;
      static_spec.is_static = true;
    }
    const DeclSpec& member_spec = allocation ? static_spec : spec;
    if (!d.asm_label.empty()) {
      s_.diag(d.name_at, Diag::not_supported, Tk::kw_asm);  // a member's asm label
      return bad();
    }
    // [class.mem.general]: a non-static data member has a complete type. A static one may take its
    // bound from its initializer (`member_function_or_static`, [class.static.data]/4).
    if (d.unknown_bound && !spec.is_static) {
      s_.diag(d.name_at, Diag::unknown_bound_member);
      return bad();
    }
    if (d.unknown_bound && member_template_) {  // a static data member template's
      s_.diag(d.name_at, Diag::not_supported, Tk::l_square);
      return bad();
    }
    if (d.qualified) {
      s_.diag(d.qualifier_at, Diag::not_supported, Tk::coloncolon);
      return bad();
    }
    const bool function = types.is_function(d.type);
    if (!function && (!spec.attributes.export_name.empty() || !d.attributes.export_name.empty())) {
      s_.diag(d.name_at, Diag::attributes_not_allowed);
      return bad();
    }
    if (!function && !spec.is_static &&
        (spec.attributes.has_any_init_priority() || d.attributes.has_any_init_priority())) {
      s_.diag(d.name_at, Diag::attributes_not_allowed);
      return bad();
    }
    if (alignment && (function || ps_.is(Tk::colon))) {
      s_.diag(alignment->at, Diag::attributes_not_allowed);
      return bad();
    }
    if (alignment && (spec.is_static || types.is_reference(d.type))) {
      s_.diag(alignment->at, Diag::not_supported, Tk::kw_alignas);
      return bad();
    }
    if (fields_only && (function || spec.is_static)) {
      s_.diag(d.name_at, Diag::not_supported, Tk::kw_enum);
      return bad();
    }
    const sema::MemberDeclRec* overridden = function && !member_template_ ? overridden_member(c.entity, d) : nullptr;
    const bool is_virtual = spec.virtual_at.has_value() || overridden;
    if (is_virtual) {
      const u32 at = spec.virtual_at.value_or(d.name_at);
      if (!function || spec.is_static) {
        s_.diag(at, Diag::virtual_placement);
        return bad();
      }
      if (!virtual_member_scope(c.entity, at)) return bad();
      if (types.has_placeholder(types.rec(d.type).inner)) {
        s_.diag(d.name_at, Diag::virtual_placeholder_return);
        return bad();
      }
      if (spec.is_consteval && s_.ins().names.spelling(d.name) == "operator=") {
        s_.diag(spec.begin, Diag::not_supported, Tk::kw_consteval);  // implicit virtual assignments (#309)
        return bad();
      }
      if (ps_.is(Tk::kw_requires)) {
        s_.diag(ps_.pos(), Diag::virtual_constraints);
        return bad();
      }
      if (d.has_noexcept) {
        const auto f = types.rec(d.type);
        // In a class template, each specialization decides it; in an ordinary class, complete-class
        // finalization (`bind_special_member_exception`) decides a deferred `noexcept(...)`.
        const bool pattern = !inst_ && !s_.template_scopes.empty();
        bool dependent = !inst_ && d.noexcept_tokens.has_value();
        if (inst_ && d.noexcept_tokens) read_deferred_noexcept(d);
        const bool nonthrowing = !dependent &&
                                 ps_.noexcept_value(d.noexcept_condition, d.ok, pattern ? &dependent : nullptr);
        if (!d.ok) return bad();
        d.type = types.function(f.inner, f.params, f.variadic, f.linkage, f.fn_cv, f.fn_ref, nonthrowing && !dependent);
      }
      if (overridden && !validate_override(d, *overridden, spec.is_consteval)) return bad();
    }
    std::optional<u32> final_at;
    if (function) {
      if (!member_virt_specifiers(overridden != nullptr, &final_at, types.is_dependent(d.type))) return bad();
      if (final_at) {
        if (!is_virtual && !may_override_dependent_base(types.is_dependent(d.type))) {
          s_.diag(*final_at, Diag::final_nonvirtual);
          return bad();
        }
        // Implicit copy and move assignment can override a virtual operator= (#309).
        if (s_.ins().names.spelling(d.name) == "operator=") {
          s_.diag(*final_at, Diag::not_supported_name, s_.ins().names.intern("final"));
          return bad();
        }
        if (it_->kind == ItemKind::function && !ps_.at_end()) {
          s_.diag(ps_.pos(), Diag::unexpected_token, ps_.kind());
          return bad();
        }
      }
      // [dcl.fct]: a non-static member of a class at namespace scope, a class template, its
      // nested classes and member templates included, keeps its ref-qualifier through
      // instantiation; the implicit object parameter carries it ([over.match.funcs]/4-5).
      EntityId enclosing = s_.world().entities.rec(c.entity).scope;
      while (enclosing != EntityId::none && (s_.world().entities.rec(enclosing).kind == sema::EntityKind::class_ ||
                                             s_.world().entities.rec(enclosing).kind == sema::EntityKind::class_template))
        enclosing = s_.world().entities.rec(enclosing).scope;
      const bool ordinary_member = !spec.is_static && p_->is_namespace(enclosing);
      if (!is_virtual && !conversion && !ordinary_member && !ps_.check_named_ref_qualifier(d)) return bad();
    }
    // A member whose type became a function type through substitution is a data member of
    // function type, which cannot exist ([temp.inst], [class.mem.general]).
    if (inst_ && types.is_function(d.type) && !d.function) {
      s_.diag(d.name_at, Diag::member_of_function_type, d.type);
      return bad();
    }
    // [dcl.stc]: mutable is allowed only on a non-static data member with a
    // non-const, non-reference type.
    if (spec.mutable_at && (function || spec.is_static ||
                           types.is_reference(d.type) || sema::Types::is_const(types.innermost_array_element(types.canonical(d.type))))) {
      s_.diag(*spec.mutable_at, Diag::mutable_placement);
      return bad();
    }
    u8 bit_width = 0;
    u8 wide_bit_width = 0;
    if (ps_.is(Tk::colon)) {
      auto width = bit_field(spec, d, c.entity);
      if (!width) return bad();
      const auto size = s_.world().target[*types.builtin_of(d.type)].size;
      bit_width = u8(std::min(int(*width), size * 8));
      if (*width != bit_width) wide_bit_width = *width;
    }
    if (it_->kind == ItemKind::class_def && contains_function_type(types, d.type)) {
      s_.diag(d.name_at, Diag::new_type_in_return_type);  // [dcl.fct]/12
      return bad();
    }
    if (types.is_function(d.type) || spec.is_static) {
      if (p_->items().items[it_->parent].unnamed_type_ordinal != items::none && p_->class_rec_is_union(it_->parent)) {
        s_.diag(d.name_at, Diag::not_supported, Tk::kw_union);
        return bad();
      }
      if (spec.is_static && !types.is_function(d.type)) {
        for (u32 p = it_->parent; p != items::none && p_->items().items[p].kind == ItemKind::class_def;
             p = p_->items().items[p].parent)
          if (p_->items().items[p].unnamed_type_ordinal != items::none) {
            s_.diag(d.name_at, Diag::unnamed_class_static_data_member, d.name);  // [class.static.data]/5
            return bad();
          }
      }
      // An explicit conversion function's declarator ends at its body, or at a trailing
      // requires-clause ([dcl.decl.general]/1), which `member_function_or_static` checks.
      if (spec.explicit_at && it_->kind == ItemKind::function && !ps_.is(Tk::kw_requires) &&
          !finish_member_definition_declarator()) return bad();
      if (!member_function_or_static(member_spec, d, c, is_virtual, final_at.has_value(), overridden)) return bad();
      if (it_->kind == ItemKind::function) return;  // its body follows the declaration part
      continue;
    }
    if (spec.is_inline || spec.is_constexpr || spec.is_consteval) {
      // Inline, constexpr, or consteval non-static data members are ill-formed.
      const Tk kw = spec.is_consteval ? Tk::kw_consteval : spec.is_inline ? Tk::kw_inline : Tk::kw_constexpr;
      s_.diag(spec.begin, Diag::not_supported, kw);
      return bad();
    }
    // [temp.pre]/2: a variable template in a class is a static data member template. (An
    // operator's name here is a function declarator that did not parse as one.)
    if (member_template_ && !s_.ins().names.spelling(d.name).starts_with("operator")) {
      s_.diag(d.name_at, Diag::data_member_template, d.name);
      return bad();
    }
    // [dcl.spec.auto.general]: a non-static data member's type has no placeholder.
    if (types.has_placeholder(d.type)) {
      s_.diag(d.name_at, Diag::auto_not_allowed);
      return bad();
    }
    // [class.mem.general]: a non-static data member has a complete object type; the class is
    // incomplete inside its own member-specification.
    if (types.is_void(d.type)) {
      s_.diag(d.name_at, Diag::void_variable, d.name);
      return bad();
    }
    if (!s_.require_complete(d.type, d.name_at)) return bad();
    if (!s_.require_concrete_object(d.type, d.name_at)) return bad();
    u8 field_alignment = 0;
    u8 written_field_alignment = 0;
    if (alignment && alignment->value && !alignment->dependent && !types.is_dependent(d.type)) {
      const auto natural = s_.layout_of(d.type, /*align=*/true);
      if (!natural) {
        s_.diag(alignment->at, Diag::not_supported, Tk::kw_alignas);
        return bad();
      }
      if (alignment->value < *natural) {
        s_.diag(alignment->at, Diag::field_alignment_weak);
        return bad();
      }
      written_field_alignment = alignment->value;
      if (written_field_alignment > *natural) field_alignment = written_field_alignment;
    }
    if (p_->class_rec_is_union(it_->parent) && !variant_member(d)) return bad();
    if (member_declared(d.name)) {
      s_.diag(d.name_at, Diag::redeclared_member, d.name);
      return bad();
    }
    ast::DeclSema sem = class_decl(c.entity, false);
    sem.kind = ast::DeclKind::data_member;
    sem.type = d.type;
    sem.bit_width = bit_width;
    sem.wide_bit_width = wide_bit_width;
    sem.field_alignment = field_alignment;
    sem.written_field_alignment = written_field_alignment;
    sem.is_mutable = spec.mutable_at.has_value();
    sem.linkage = ast::Linkage::none;
    sem.flags = sema::decl_flag::definition;
    if (shared_overlap || layout_attribute(p_->region(), it_->begin + d.begin, ps_.index(),
                                           LayoutAttributes::affecting_layout, {}, "no_unique_address")) {
      const NameId attr_name = s_.ins().names.intern("no_unique_address");
      const NodeId attr = s_.node(ast::Attribute{s_.no_name(), attr_name, b_.list({})}, d.begin, d.begin).id;
      sem.attributes = b_.seq({attr});
    }
    sem.entity = s_.world().entities.entity(
        {sema::EntityKind::data_member, d.name, d.type, LangLinkage::cxx, ast::Linkage::none, {}, c.entity});
    // A default member initializer ([class.mem.general]) is a complete-class context: it is
    // checked after the class is complete. Retain its tokens for that check and for replay.
    // A scalar constant is also kept for initialization paths that use its value.
    Ex init;
    ConstId value = ConstId::none;
    if (ps_.is(Tk::equal) || ps_.is(Tk::l_brace)) {
      bool braced = ps_.is(Tk::l_brace) || ps_.kind(1) == Tk::l_brace;
      const auto form = ps_.accept(Tk::equal) ? sema::Construction::copy_list : sema::Construction::direct_list;
      u32 from = ps_.pos();
      std::optional<Program::Dmi> written;
      if (inst_) {
        // [temp.inst]/12: parsing or folding a default member initializer can instantiate a
        // scoped enumeration through another dependency. Reuse the pattern's token extent.
        const auto declarations = p_->item_sema(k_).value.decls;
        if (decls_.size() < s_.ins().seqs.size(declarations)) {
          const auto field = s_.ins().seqs.at(declarations, decls_.size());
          written = p_->dmi(field.entity);
        }
      }
      if (written && written->begin == it_->begin + from) {
        ps_.seek(written->end);
        written->type = d.type;
        p_->set_dmi(sem.entity, *written);
      } else {
        const std::size_t n = s_.diag_count();
        init = ps_.member_initializer(d.type, braced, form);
        // A value that observed constant evaluation is not kept: most uses run at run time.
        auto v = init.ok() && types.is_scalar(d.type) ? constant_initializer(init, false) : std::nullopt;
        s_.truncate_diags(n);
        if (v) value = *v;
        else init = {};
        p_->set_dmi(sem.entity, {.item = k_, .begin = it_->begin + from, .end = it_->begin + ps_.pos(),
                                .type = d.type, .braced = braced, .form = form});
      }
    }
    s_.own.push_back({d.name, sem});
    declarators_.push_back(s_.node(ast::Declarator{u32(decls_.size()), sema::Sema::at(init, d.begin), value}, d.begin, ps_.pos()));
    decls_.push_back(sem);
  } while (ps_.accept(Tk::comma));
  if (!ps_.expect(Tk::semi)) bad();
}

auto ItemAnalysis::bit_field(const DeclSpec& spec, const parse::Declarator& d, EntityId owner) -> std::optional<u8> {
  const auto& items = p_->items().items;
  const items::Item& record = items[it_->parent];
  // The first slice covers a non-template record without bases or layout attributes.
  auto attributed = [&](u32 begin, u32 end) {
    return layout_attribute(p_->region(), begin, end, LayoutAttributes::any);
  };
  const auto type = s_.types().builtin_of(d.type);
  const auto size = type ? s_.world().target[*type].size : 0;
  // An unnamed bit-field shall not be cv-qualified ([class.bit]/2, CWG2229).
  if (!d.named && sema::Types::cv(s_.types().canonical(d.type)) != sema::Cv::none) {
    s_.diag(ps_.pos(), Diag::unnamed_bit_field_cv);
    return std::nullopt;
  }
  // An unnamed bit-field in a namespace-scope anonymous union affects the record's layout
  // but introduces no variant name ([class.bit]/2).
  const bool namespace_padding = !d.named && record.anonymous_union_variable && record.local_owner == items::none &&
      (record.parent == items::none || items[record.parent].kind != ItemKind::class_def);
  if (d.name_at != d.begin || d.template_args || member_template_ || spec.is_static || !q_.defining_bases(owner).empty() ||
      (p_->class_rec_is_union(it_->parent) && !namespace_padding) || record.template_depth != 0 || record.specialization ||
      sema::Types::cv(s_.types().canonical(d.type)) != sema::Cv::none ||
      !type || !ast::is_integral(*type) || *type == sema::Builtin::bool_ || size == 0 || size > 8 ||
      attributed(record.begin, record.brace_begin) || attributed(it_->begin, ps_.index())) {
    s_.diag(ps_.pos(), Diag::bit_field_declaration);
    return std::nullopt;
  }
  ps_.bump();
  u32 at = ps_.pos();
  Ex e = s_.promote(ps_.constant_expression());
  if (!e.ok()) return std::nullopt;
  std::optional<ConstId> v;
  if (s_.types().is_integral(e.type())) v = sema::Evaluator(s_, q_).evaluate(e).value;
  auto& values = s_.world().values;
  const bool known = v && values.rec(*v).kind == sema::ValueKind::integer && !values.rec(*v).wide;
  const u64 width = known ? values.rec(*v).bits : 0;
  // Only an unnamed bit-field can have width zero ([class.bit]/1).
  if (!known || (width == 0 && d.named) || width > 255) {
    s_.diag(at, d.named ? Diag::bit_field_width : Diag::unnamed_bit_field_width);
    return std::nullopt;
  }
  if (ps_.is(Tk::equal) || ps_.is(Tk::l_brace)) {
    // [class.mem.general]/10: only a data member has a default member initializer.
    s_.diag(ps_.pos(), d.named ? Diag::bit_field_initializer : Diag::unnamed_bit_field_initializer);
    return std::nullopt;
  }
  // GCC names an unnamed one `<anonymous>`; Clang warns only for a named one.
  const auto mode = s_.compatibility();
  if (width > u64(size * 8) && (mode == ast::Compatibility::gcc || (mode == ast::Compatibility::clang && d.named))) {
    const auto loc = s_.diagnostic_location(at);
    const auto range = engine::DiagnosticRange{loc, ps_.pos() - at};
    const auto requested = s_.arg(width);
    const auto available = s_.arg(u64(size * 8));
    const auto help = engine::DiagnosticNote{std::nullopt, sema::diag_id(Diag::bit_field_width_help), {available}, true};
    if (mode == ast::Compatibility::gcc) {
      auto record_name = s_.arg(s_.world().entities.rec(owner).name);
      auto member_name = s_.arg(d.named ? d.name : s_.ins().names.intern("<anonymous>"));
      s_.emit_diagnostic({loc, sema::diag_id(Diag::bit_field_excess_width),
                          {record_name, member_name, requested, available}, range, {help}});
    } else {
      s_.emit_diagnostic({loc, sema::diag_id(Diag::bit_field_truncated_width), {s_.arg(d.name), requested, available}, range, {help}});
    }
  }
  return u8(width);
}

// An unnamed bit-field ([class.bit]/2): its declared type and width, for the layout of the class.
auto ItemAnalysis::unnamed_bit_field(const DeclSpec& spec, EntityId owner) -> bool {
  parse::Declarator d;
  d.type = spec.type;
  d.begin = d.name_at = ps_.pos();
  // GCC accepts a cv-qualified one, which CWG2229 makes ill-formed: in GCC mode the qualifiers go.
  if (s_.compatibility() == ast::Compatibility::gcc) d.type = sema::Types::unqualified(s_.types().canonical(d.type));
  if (spec.is_inline || spec.is_constexpr || spec.is_consteval || spec.virtual_at) {
    s_.diag(spec.begin, Diag::bit_field_declaration);
    return false;
  }
  const auto width = bit_field(spec, d, owner);
  if (!width) return false;
  const auto size = s_.world().target[*s_.types().builtin_of(d.type)].size;
  const u8 bit_width = u8(std::min(int(*width), size * 8));
  p_->unnamed_bit_fields_[k_].push_back({u32(decls_.size()), d.type, bit_width, *width != bit_width ? *width : u8(0)});
  return true;
}

auto ItemAnalysis::friend_declaration() -> void {
  DeclAttributes leading_attrs;
  std::vector<ast::AnnotationSema> annotations;
  const u32 leading_at = ps_.pos();
  ps_.skip_attributes(&leading_attrs, Parser::attr_std | Parser::attr_gnu, &annotations);
  if (leading_attrs.has_any_init_priority()) {
    s_.diag(leading_at, Diag::attributes_not_allowed);
    return bad();
  }
  std::optional<u32> friend_at;
  if (ps_.is(Tk::kw_friend)) {
    friend_at = ps_.pos();
    ps_.bump();
  }
  // [class.friend], [temp.friend]: look up and substitute the type of the friend.
  // The designated class need not be complete here. The declaration introduces no name.
  if (friend_at && ps_.is(Tk::identifier) && ps_.kind(1) == Tk::semi) {
    const NameId name = ps_.name_of(ps_.tok());
    const auto* param = s_.declared_template_param(name);
    if (param && param->kind == ast::TemplateArgKind::type && !param->pack) {
      const auto type = s_.class_template_parameter_type(*param, name, ps_.pos());
      if (!type) return bad();
      auto& types = s_.types();
      const EntityId entity = types.is_class(*type) ? types.class_of(*type) : EntityId::none;
      auto sem = class_decl(entity, false);
      sem.type = *type;
      sem.flags = sema::decl_flag::friend_;
      decls_.push_back(sem);
      ps_.bump();
      ps_.bump();
      return;
    }
  }
  const bool definition = it_->kind == ItemKind::function;
  if (!definition && !annotations.empty()) {
    s_.diag(annotations.front().offset, Diag::attributes_not_allowed);
    return bad();
  }
  // [temp.friend]: in a class template, a friend function definition defines a function for
  // each specialization (`templated_friend`); its other friends are not supported yet (#259).
  const bool templated = !p_->enclosing_heads(k_).empty() || inst_;
  // `template <…> friend R f(…) {…}`: a friend function template the class defines;
  // `template <…> friend R f(…);`: one of the namespace's that the class befriends.
  bool friend_template = false;
  std::optional<Parser::ClauseDepthScope> clause_depth;
  if (ps_.is(Tk::kw_template) && ps_.kind(1) == Tk::less && !friend_at &&
      (p_->namespace_class_friend(k_) || p_->namespace_class_template_friend(k_) ||
       (definition && p_->member_class_template_friend(k_)))) {
    const u32 head_at = ps_.pos();
    const u16 depth = u16(p_->enclosing_heads(k_).size());
    if (!ps_.template_head(depth)) return bad();
    // A declaration of the namespace's template: its clauses as that template's ([temp.over.link]/6).
    if (!definition) clause_depth.emplace(ps_, depth);
    head_requires_clause();
    if (!definition && ps_.is(Tk::kw_friend) && (ps_.kind(1) == Tk::kw_class || ps_.kind(1) == Tk::kw_struct))
      return friend_class_template_rest(head_at);
    // [temp.param]/12: only a friend template's definition gives a default template argument.
    if (!definition && std::ranges::any_of(s_.template_scopes.back(), &ast::TemplateParamSema::has_default)) {
      s_.diag(head_at, Diag::friend_function_template_default);
      return bad();
    }
    // [temp.local]/6: its parameters do not take the class template's names.
    for (std::size_t h = 0; h + 1 < s_.template_scopes.size(); ++h)
      for (const ast::TemplateParamSema& outer : s_.template_scopes[h])
        for (const ast::TemplateParamSema& own : s_.template_scopes.back())
          if (own.name == outer.name && own.name != s_.no_name()) {
            s_.diag(0, Diag::redeclared_local, own.name);
            return bad();
          }
    friend_template = true;
  }
  if (ps_.is(Tk::kw_template) && ps_.kind(1) == Tk::less && !definition && !friend_at) return friend_class_template();
  // A class template's friend classes are analysed again in each specialization, with its
  // arguments; a friend function it declares without defining is not supported yet (#259).
  if (ps_.is(Tk::kw_template) ||
      (templated && definition && !p_->namespace_class_template_friend(k_) && !p_->member_class_template_friend(k_))) {
    s_.diag(friend_at.value_or(ps_.pos()), Diag::not_supported, Tk::kw_friend);  // in or of a template (#259)
    return bad();
  }
  sema::Types& types = s_.types();
  ast::DeclSema sem = class_decl(EntityId::none, false);
  sem.flags = sema::decl_flag::friend_;
  // `friend class X;`: the class lookup finds, else one the declaration introduces in the
  // innermost enclosing namespace ([dcl.type.elab]/4, [namespace.memdef]/3).
  if (friend_at && (ps_.is(Tk::kw_class) || ps_.is(Tk::kw_struct)) && ps_.kind(1) == Tk::identifier &&
      ps_.kind(2) == Tk::semi) {
    NameId n = ps_.name_of(ps_.tok(1));
    // [dcl.type.elab]/2: a class-key does not take a template parameter's name.
    if (s_.declared_template_param(n)) {
      s_.diag(ps_.pos() + 1, Diag::elaborated_template_param, n);
      return bad();
    }
    auto t = s_.class_name(n, false);
    sem.entity = t && types.is_class(*t) ? types.class_of(*t) : introduce_namespace_class(n);
    decls_.push_back(sem);
    ps_.bump();
    ps_.bump();
    ps_.bump();
    return;
  }
  DeclSpec spec = ps_.decl_specifiers(false, &friend_at);
  if (!spec.ok || !friend_at) return bad();
  if (spec.attributes.has_any_init_priority()) {
    s_.diag(spec.begin, Diag::attributes_not_allowed);
    return bad();
  }
  if (!spec.annotations.empty() && !definition) {
    s_.diag(spec.annotations.front().offset, Diag::attributes_not_allowed);
    return bad();
  }
  spec.annotations = std::move(annotations);
  if (ps_.accept(Tk::semi)) {
    // A dependent type in a class template's pattern: each specialization's friend is its own.
    if (templated && !types.is_class(spec.type) && types.is_dependent(spec.type)) return;
    if (!types.is_class(spec.type)) {
      s_.diag(spec.begin, Diag::not_supported, Tk::kw_friend);  // a friend that is not a class
      return bad();
    }
    sem.entity = types.class_of(spec.type);
    decls_.push_back(sem);
    return;
  }
  if (templated && !definition && !friend_template) {
    s_.diag(*friend_at, Diag::not_supported, Tk::kw_friend);  // a friend function of a template (#259)
    return bad();
  }
  parse::Declarator d = ps_.declarator(spec.type, false);
  if (!d.ok || !d.named) return bad();
  if (d.attributes.has_any_init_priority()) {
    s_.diag(d.name_at, Diag::attributes_not_allowed);
    return bad();
  }
  // A friend function definition's trailing requires-clause ([dcl.decl.general]/4), with its
  // parameters in scope. A friend function template's is part of its associated constraints
  // ([temp.constr.decl]/3); a non-template friend's, in a class template, is read as a member's
  // is, so each specialization's has its arguments substituted ([temp.friend]/9). A friend that
  // is not templated cannot have one ([dcl.decl.general]/4).
  if ((definition || friend_template) && types.is_function(d.type) && ps_.is(Tk::kw_requires)) {
    if (friend_template) {
      trailing_requires_clause(d.params);
    } else if (!member_requires_clause(d.params, std::nullopt, p_->items().items[it_->parent].template_depth != 0)) {
      return bad();
    }
  }
  // [dcl.attr.annotation]: a non-defining friend declaration cannot have an annotation.
  if (!definition && !d.annotations.empty()) {
    s_.diag(d.annotations.front().offset, Diag::attributes_not_allowed);
    return bad();
  }
  if (literal_operator_named(d.name) &&
      (!defaults_allowed(d.params, types.is_function(d.type), d.name) || !literal_operator_ok(spec, d, LangLinkage::cxx, false)))
    return bad();
  const bool c_context = enclosing_linkage() == LangLinkage::c;
  const Tk name_token = p_->region().tokens[it_->begin + d.name_at].kind;
  const std::string_view name = s_.ins().names.spelling(d.name);
  // An operator-function-id that names a punctuator ([over.oper.general]); `declare` checks that
  // a non-member can have it, and its parameters.
  const bool operator_function = name_token == Tk::kw_operator && name.size() > 8 && name.starts_with("operator") &&
                                 !literal_operator_named(d.name) && !sema::is_allocation_name(name) &&
                                 name != lex::conversion_function_name;
  const bool ordinary = (definition || !c_context) && !d.qualified && !d.template_args &&
                        (p_->namespace_class_friend(k_) || templated) &&
                        (name_token == Tk::identifier || operator_function);
  const bool deleted_operator = operator_function && deleted_body();
  // [class.compare.default]: `friend bool operator==(C, C) = default;`, and `<=>` likewise.
  const bool defaulted_comparison = definition && name_token == Tk::kw_operator &&
                                    (name == "operator==" || name == "operator<=>") && p_->defaulted_body(k_);
  const Tk body_start = it_->has_body() ? p_->region().tokens[it_->body_begin].kind : Tk::eof;
  if (!types.is_function(d.type) ||
      (definition ? !ordinary || !d.function || !ps_.at_end() || !it_->has_body() ||
                      (body_start != Tk::l_brace && body_start != Tk::kw_try && !deleted_operator && !defaulted_comparison)
                  : !ps_.is(Tk::semi))) {
    s_.diag(d.name_at, Diag::not_supported, Tk::kw_friend);
    return bad();
  }
  // A non-defining friend may name a function template already declared in a namespace.
  const bool qualified_friend_template = d.qualified && d.scope.ns && !d.template_args &&
                                         name_token == Tk::identifier && friend_template && !definition;
  if (friend_template && !definition && !ordinary && !qualified_friend_template) {
    s_.diag(d.name_at, Diag::not_supported, Tk::kw_friend);
    return bad();
  }
  if (defaulted_comparison) {
    if (friend_template) {
      s_.diag(d.name_at, Diag::not_supported, Tk::kw_default);
      return bad();
    }
    // In a class template, the pattern's parameters are the current instantiation's, and each
    // specialization checks its own (#295).
    const EntityId owner = inst_ ? inst_->spec : p_->class_entity(it_->parent);
    if (!defaulted_comparison_ok(d, types.class_type(owner), false)) return bad();
    // [dcl.fct.def.default]: implicitly constexpr; constexpr-suitable or not, a call is
    // constant only when its subobject comparisons are ([expr.const]).
    if (!spec.is_consteval) spec.is_constexpr = true;
  }
  if (d.explicit_object_at) {  // [dcl.fct]/6: a friend declares no member function
    s_.diag(*d.explicit_object_at, Diag::explicit_object_position);
    return bad();
  }
  if (ordinary || qualified_friend_template) {
    if (c_context) {
      s_.diag(*friend_at, Diag::friend_c_linkage);
      return bad();
    }
    // [dcl.fct.default]/4 imposes separate requirements on defaults written in a friend.
    if (spec.is_static || spec.is_extern || spec.is_typedef ||
        std::ranges::any_of(d.params, [](const parse::Param& p) {
          return p.default_arg != NodeId::none || p.default_tokens.has_value();
        })) {
      s_.diag(*friend_at, Diag::not_supported, Tk::kw_friend);
      return bad();
    }
    if (friend_template && !definition) return friend_function_template(spec, d);
    if (templated || friend_template) return templated_friend(spec, d, friend_template);
    if (!declare(spec, std::move(d), LangLinkage::cxx, false, definition, /*ordinary_friend=*/true)) return bad();
    p_->ordinary_friend_items_.insert(k_);
    if (!definition) ps_.expect(Tk::semi);
    return;
  }
  sem.kind = ast::DeclKind::function;
  sem.type = d.type;
  sem.has_written_noexcept = d.has_noexcept;
  sem.has_trailing_return = d.trailing_return;
  if (d.qualified && d.scope.ns) {
    // `friend R ::f(…);`, `friend R N::f(…);`: a function the namespace declared earlier.
    auto f = s_.namespace_function(*d.scope.ns, d.name, d.type);
    if (!f) {
      s_.diag(d.name_at, Diag::no_friend_match, d.name);
      return bad();
    }
    sem.entity = *f;
  } else if (d.qualified) {
    // A member function of another, complete class: its declaration with this type.
    if (!d.scope.type || !types.is_class(*d.scope.type) || !s_.require_complete(*d.scope.type, d.qualifier_at)) return bad();
    EntityId other = types.class_of(*d.scope.type);
    const sema::ClassRec* r = p_->classes_.find(other);
    const sema::MemberDeclRec* m = nullptr;
    if (r)
      for (const sema::MemberDeclRec& x : r->members)
        if (x.name == d.name && x.is_function && types.canonical(x.type) == types.canonical(d.type)) m = &x;
    if (!m) {
      s_.diag(d.name_at, Diag::no_member_declared, d.name, *d.scope.type);
      return bad();
    }
    // [dcl.inline]: a friend declaration using inline must define the function or
    // follow an inline declaration. This path handles nondefining member friends.
    if (m->is_virtual && spec.is_inline) {
      const auto earlier = p_->declaration(m->entity, k_);
      if (!earlier || !(earlier->flags & sema::decl_flag::inline_)) {
        s_.diag(*friend_at, Diag::not_supported, Tk::kw_friend);
        return bad();
      }
    }
    if (m->is_virtual && layout_attribute(p_->region(), it_->begin, it_->end, LayoutAttributes::any))
      p_->unapplied_declaration_attributes_.insert(m->entity);
    sem.entity = m->entity;
  } else {
    // The function of the innermost enclosing namespace with this name and type
    // ([namespace.memdef]/3), whose namespace-scope declarations name the same entity.
    sem.entity = s_.world().entities.entity(
        {sema::EntityKind::function, d.name, d.type, LangLinkage::cxx, ast::Linkage::external, {}, ns_entity()});
  }
  decls_.push_back(sem);
  ps_.expect(Tk::semi);
}

auto ItemAnalysis::friend_class_template() -> void {
  const u32 at = ps_.pos();
  if (!ps_.template_head(u16(p_->enclosing_heads(k_).size()))) return bad();
  head_requires_clause();
  friend_class_template_rest(at);
}

auto ItemAnalysis::friend_class_template_rest(u32 at) -> void {
  const auto unsupported = [&] {
    s_.diag(at, Diag::not_supported, Tk::kw_friend);
    return bad();
  };
  if (!ps_.is(Tk::kw_friend) || (ps_.kind(1) != Tk::kw_class && ps_.kind(1) != Tk::kw_struct)) return unsupported();
  // The name, after a namespace or an enclosing class if it is qualified.
  u32 next = 2;
  std::optional<EntityId> ns;
  std::optional<EntityId> member_owner;
  if (ps_.kind(2) != Tk::identifier || ps_.kind(3) == Tk::coloncolon) {
    auto scope = ps_.nested_name(2, next);
    if (!scope) return unsupported();
    if (scope->ns && !scope->type) {
      ns = scope->ns;
    } else if (scope->type && s_.types().is_class(*scope->type)) {
      const EntityId owner = s_.types().class_of(*scope->type);
      if (!s_.encloses_current_class(owner)) return unsupported();
      member_owner = owner;
    } else {
      return unsupported();
    }
  }
  if (ps_.kind(next) != Tk::identifier || ps_.kind(next + 1) != Tk::semi) return unsupported();
  const std::vector<ast::TemplateParamSema>& head = s_.template_scopes.back();
  if (!pack_last(head)) {
    s_.diag(at, Diag::pack_not_last);
    return bad();
  }
  // [temp.param]/12: a friend class template's declaration gives no default arguments.
  if (std::ranges::any_of(head, &ast::TemplateParamSema::has_default)) {
    s_.diag(at, Diag::friend_template_default);
    return bad();
  }
  const u32 name_at = ps_.pos() + next;
  const NameId name = ps_.name_of(ps_.tok(next));
  // [temp.local]/6: neither its parameters nor its name redeclare a template parameter in scope.
  for (std::size_t h = 0; h < s_.template_scopes.size(); ++h)
    for (const ast::TemplateParamSema& outer : s_.template_scopes[h]) {
      const bool shadowed = h + 1 < s_.template_scopes.size() &&
                            std::ranges::any_of(head, [&](const ast::TemplateParamSema& own) { return own.name == outer.name; });
      if (outer.name != s_.no_name() && (shadowed || (!ns && !member_owner && outer.name == name))) {
        s_.diag(shadowed ? at : name_at, Diag::redeclared_local, outer.name);
        return bad();
      }
    }
  // A using-directive contributes at its common ancestor ([namespace.udir]), which can
  // be outside the innermost namespace that unqualified friend lookup may consider.
  // The elaborated name is looked up as a type ([basic.lookup.elab]).
  std::vector<ast::DeclSema> found;
  if (member_owner) {
    auto member = s_.member_alias_template(*member_owner, name);
    if (!member) member = q_.enclosing_earlier_member(*member_owner, name, /*type_only=*/true, nullptr);
    if (member && member->entity != EntityId::none && s_.world().entities.rec(member->entity).scope == *member_owner)
      found.push_back(*member);
  } else {
    found = ns ? q_.namespace_members(*ns, name, /*type_only=*/true) : q_.friend_namespace_decls(ns_entity(), name);
  }
  EntityId templ = EntityId::none;
  for (const ast::DeclSema& prior : found) {
    if (prior.entity == EntityId::none || (prior.flags & sema::decl_flag::friend_) ||
        (prior.flags & (sema::decl_flag::specialization | sema::decl_flag::partial)))
      continue;
    // [basic.scope.scope]/4: another kind of entity of this name in the namespace.
    if (prior.kind != ast::DeclKind::class_ || !(prior.flags & sema::decl_flag::template_)) {
      s_.diag(name_at, Diag::conflicting_declaration, name);
      return bad();
    }
    if (prior.entity == templ) continue;
    if (templ != EntityId::none) {
      s_.diag(name_at, Diag::ambiguous_name, name);
      return bad();
    }
    const auto prior_head = s_.world().ins.seqs.elements(prior.template_params);
    auto match = same_template_head(prior_head, head);
    if (match != true) {
      s_.diag(name_at, match ? Diag::conflicting_declaration : Diag::friend_template_head_not_supported, name);
      return bad();
    }
    if (member_owner &&
        (!std::ranges::equal(prior_head, head, {}, &ast::TemplateParamSema::type_constraint,
                            &ast::TemplateParamSema::type_constraint) || prior.constraints != associated_constraints())) {
      s_.diag(name_at, Diag::no_friend_match, name);
      return bad();
    }
    templ = prior.entity;
  }
  if (templ == EntityId::none) {
    if (ns || member_owner) {
      s_.diag(name_at, Diag::no_friend_match, name);
      return bad();
    }
    if (q_.namespace_binds_name(ns_entity(), name)) {
      s_.diag(name_at, Diag::conflicting_declaration, name);
      return bad();
    }
    // Its head as the namespace's declaration of the template has it, at depth 0, so that
    // declaration names the same entity ([temp.over.link]/6).
    std::vector<ast::TemplateParamSema> own = head;
    for (ast::TemplateParamSema& p : own) {
      if (p.kind == ast::TemplateArgKind::value) p.type = s_.rebased(p.type, head);
      p.depth = 0;
    }
    sema::EntityRec t{sema::EntityKind::class_template, name, {}, LangLinkage::cxx, ast::Linkage::external, {}, ns_entity()};
    t.head = head_fp(own);
    templ = s_.world().entities.entity(t);
  }
  ast::DeclSema sem = class_decl(templ, false);
  sem.flags = sema::decl_flag::friend_;
  decls_.push_back(sem);
  while (!ps_.is(Tk::semi)) ps_.bump();
  ps_.bump();
}


// [dcl.align]: a class template's or partial specialization's class-head alignment, for one of
// its specializations. Each operand is evaluated again with the specialization's arguments
// bound, then the alignment is checked against the instantiated class's natural alignment, as
// `validate_class_alignment` checks an ordinary class's. None when the class keeps its natural
// alignment; a diagnosed operand or a weaker request leaves it at its natural alignment too.
std::optional<u8> Program::instantiate_class_alignment(EntityId spec, u32 item, u32 point, sema::ClassRec& record,
                                                      std::span<const ast::TemplateParamSema> params,
                                                      const sema::Bindings& args) {
  const auto written = class_template_alignments_.find(item);
  if (written == class_template_alignments_.end()) return std::nullopt;
  const Program::ClassAlignment& pattern = written->second;
  std::vector<engine::Diagnostic> sink;
  ast::Builder b(w_->ins, &arena_);
  AtItem q(*this, item, false);
  q.at_point = point;
  sema::Sema s(*w_, b, q, sink, id(item), 0);
  auto flush = [&] {
    for (engine::Diagnostic& d : sink)
      if (!std::ranges::contains(end_diags_, d)) end_diags_.push_back(std::move(d));
  };
  const bool gcc = compatibility() == ast::Compatibility::gcc;
  u8 value = pattern.value;
  u32 at = pattern.at;
  if (pattern.dependent) {
    value = 0;
    const items::Item& it = items_->items[item];
    for (const auto& [begin, end] : pattern.specifiers) {
      s.template_scopes.clear();
      s.template_scopes.emplace_back(params.begin(), params.end());
      s.template_args = args;
      sema::Sema::ImmediateReferenceScope references(s, /*allowed=*/true);
      sema::Sema::ClassAlignmentOperand operand_context(s);
      Parser ps(*r_, it.begin, end, s);
      ps.set_questions(q);
      ps.seek(begin);
      const u32 here = ps.pos();
      ps.bump();  // alignas
      if (!ps.expect(Tk::l_paren)) return flush(), std::nullopt;
      const auto diags = s.diag_count();
      AlignmentOperand read;
      try {
        read = read_alignment_operand(ps, s, here);
      } catch (const TooDeep&) {
        // The parser has already diagnosed the resource limit.
      }
      if (!read.ok || read.dependent || s.has_error_since(diags)) return flush(), std::nullopt;
      for (const Ex& e : read.values) {
        const auto element = alignment_value(s, q, e, here, /*field=*/false);
        if (!element) return flush(), std::nullopt;
        // GCC takes the last nonzero request; the draft and Clang the strictest ([dcl.align]/5).
        if (gcc ? *element != 0 : *element > value) {
          value = *element;
          at = here;
        }
      }
    }
  }
  if (!value) return flush(), std::nullopt;
  bool overflow = false;
  const auto layout = s.record_layout(record, spec, &overflow);
  if (!layout) {
    if (!overflow) s.diag(at, Diag::not_supported, Tk::kw_alignas);
    return flush(), std::nullopt;
  }
  if (class_layout_uncertain(spec, record, item)) {
    s.diag(at, Diag::class_alignment_uncertain_layout);
    return flush(), std::nullopt;
  }
  // GCC ignores a weaker request; the draft and Clang reject it ([dcl.align]/5).
  if (value < layout->align && !gcc) s.diag(at, Diag::class_alignment_weak);
  flush();
  if (value <= layout->align) return std::nullopt;
  return value;
}

}  // namespace ycxx::parse
