// Module implementation unit for ycxx.parse: the table group of a dynamic class with virtual
// bases, as far as the class alone decides it (#1780). Its final overriders, vcall entries and
// virtual thunks' vcall offsets follow Itanium C++ ABI §2.5.2, §2.5.3 and §3.2.3. The design
// check for #1780 step 3 (Fable) verified these rules against Clang and GCC.
// Kept out of parse.cppm so routine edits do not regenerate the ycxx.parse BMI.
module ycxx.parse;

import std;
import ycxx.ast;
import ycxx.engine;
import ycxx.sema;
import ycxx.lex;

namespace ycxx::parse {

bool Program::same_virtual_signature(EntityId a, EntityId b) const {
  const auto& x = w_->entities.rec(a);
  const auto& y = w_->entities.rec(b);
  if (x.kind != y.kind) return false;
  if (x.kind == sema::EntityKind::destructor) return true;
  if (x.name != y.name) return false;
  const auto& interner = w_->ins.types;
  const auto fx = interner.get<ast::TFunction>(w_->types.canonical(x.type));
  const auto fy = interner.get<ast::TFunction>(w_->types.canonical(y.type));
  if (fx.params != fy.params || fx.variadic != fy.variadic || fx.cv != fy.cv || fx.ref != fy.ref) return false;
  if (w_->ins.names.spelling(x.name) != lex::conversion_function_name) return true;
  return w_->types.canonical(w_->types.rec(x.type).inner) == w_->types.canonical(w_->types.rec(y.type).inner);
}

// §2.5.3 category 3, in the order both Clang and GCC use: a non-primary base contributes its own
// whole list, by recursion, rather than the preorder the ABI's text describes.
std::vector<sema::VcallEntry> Program::vcall_entries(const sema::ClassRec& rec, const sema::DynamicClass& out) {
  std::vector<sema::VcallEntry> list;
  const auto same = [&](const sema::VirtualSlot& a, const sema::VirtualSlot& b) {
    const bool da = a.kind != sema::VirtualSlotKind::function;
    const bool db = b.kind != sema::VirtualSlotKind::function;
    if (da || db) return da && db;
    return same_virtual_signature(a.function, b.function);
  };
  const auto add = [&](std::span<const sema::VcallEntry> entries, std::optional<u32> step) {
    for (const sema::VcallEntry& e : entries) {
      if (std::ranges::any_of(list, [&](const sema::VcallEntry& x) { return same(x.function, e.function); })) continue;
      sema::VcallEntry entry{e.function, {}};
      if (step) entry.path.push_back(*step);
      entry.path.insert(entry.path.end(), e.path.begin(), e.path.end());
      list.push_back(std::move(entry));
    }
  };
  const auto base_list = [&](u32 i) {
    const sema::ClassRec* base = classes_.find(rec.bases[i].cls);
    return base && base->dynamic ? std::span<const sema::VcallEntry>(base->dynamic->vcalls) : std::span<const sema::VcallEntry>{};
  };
  if (out.primary_base) add(base_list(out.primary), out.primary);
  std::vector<sema::VcallEntry> own;
  for (const sema::MemberDeclRec& m : rec.members) {
    if (!m.is_virtual || m.is_consteval) continue;
    own.push_back({{m.entity, m.is_dtor ? sema::VirtualSlotKind::complete_destructor : sema::VirtualSlotKind::function, m.is_pure}, {}});
  }
  // An implicit virtual destructor counts as declared at the end (§2.5.2).
  if (rec.virtual_destructor && rec.declared_destructor == EntityId::none && rec.destructor != EntityId::none)
    own.push_back({{rec.destructor, sema::VirtualSlotKind::complete_destructor, false}, {}});
  add(own, std::nullopt);
  for (u32 i = 0; i < rec.bases.size(); ++i)
    if (!rec.bases[i].virtual_ && !(out.primary_base && i == out.primary)) add(base_list(i), i);
  return list;
}

bool Program::virtual_group(u32 item, EntityId cls, const sema::ClassRec& rec, sema::DynamicClass* out,
                            std::vector<engine::Diagnostic>* diags) {
  using sema::Subobject;
  const auto record = [&](EntityId k) -> const sema::ClassRec* { return k == cls ? &rec : classes_.find(k); };
  const auto dynamic_of = [&](EntityId k) -> const sema::DynamicClass* {
    if (k == cls) return out;
    const auto* r = record(k);
    return r && r->dynamic ? &*r->dynamic : nullptr;
  };
  const auto is_dynamic = [&](EntityId k) {
    const auto* r = record(k);
    return r && (r->polymorphic || r->vbase_layout);
  };
  const auto primary_of = [&](EntityId k) -> std::optional<u32> {
    if (const auto* d = dynamic_of(k)) return d->primary_base ? std::optional(d->primary) : std::nullopt;
    const auto* r = record(k);
    if (!r || !r->vbase_layout || r->vbase_layout->vptr || r->vbase_layout->nonvirtual.empty()) return std::nullopt;
    return r->vbase_layout->nonvirtual.front();
  };
  // The final-overrider rule also applies when the class has no supported ABI layout.
  std::map<EntityId, std::vector<EntityId>> virtual_bases;
  const auto vbases_of = [&](this auto&& self, EntityId k) -> std::span<const EntityId> {
    const auto* r = record(k);
    if (!r) return {};
    if (r->vbase_layout) return r->vbase_layout->virtual_bases;
    auto [entry, fresh] = virtual_bases.try_emplace(k);
    auto& bases = entry->second;
    if (fresh) {
      const auto add = [&](EntityId v) {
        if (!std::ranges::contains(bases, v)) bases.push_back(v);
      };
      for (const auto& edge : r->bases) {
        if (edge.virtual_) add(edge.cls);
        for (EntityId v : self(edge.cls)) add(v);
      }
    }
    return bases;
  };
  const auto shared_bases = vbases_of(cls);
  if (!out && shared_bases.empty()) return true;
  // Every subobject: the class's nonvirtual tree, then each virtual base's.
  struct Node {
    Subobject subobject;
    EntityId cls = EntityId::none;
  };
  std::vector<Node> nodes;
  constexpr std::size_t node_limit = 1 << 14;
  const auto tree = [&](this auto&& self, const Subobject& sub, EntityId k) -> bool {
    if (nodes.size() >= node_limit) return false;
    nodes.push_back({sub, k});
    const auto* r = record(k);
    if (!r) return false;
    for (u32 i = 0; i < r->bases.size(); ++i) {
      if (r->bases[i].virtual_) continue;
      Subobject next = sub;
      next.path.push_back(i);
      if (!self(next, r->bases[i].cls)) return false;
    }
    return true;
  };
  if (!tree({EntityId::none, {}}, cls)) return false;
  for (EntityId v : shared_bases)
    if (!tree({v, {}}, v)) return false;
  const auto class_of = [&](const Subobject& sub) {
    EntityId k = sub.root == EntityId::none ? cls : sub.root;
    for (u32 step : sub.path) k = record(k)->bases[step].cls;
    return k;
  };
  const auto nvcontains = [](const Subobject& t, const Subobject& s) {
    return t.root == s.root && t.path.size() <= s.path.size() && std::ranges::equal(t.path, s.path | std::views::take(t.path.size()));
  };
  // `s` is `t` or a base class subobject of it: below it nonvirtually, or in one of its class's
  // virtual bases, each of which is a single subobject of the class.
  const auto contains = [&](const Subobject& t, const Subobject& s) {
    return nvcontains(t, s) || (s.root != EntityId::none && std::ranges::contains(vbases_of(class_of(t)), s.root));
  };
  // The declaration in class `k` that overrides a slot's function, if any ([class.virtual]/2).
  const auto own_destructor = [&](sema::VirtualSlotKind kind) {
    const auto at = std::ranges::find(out->slots, kind, &sema::VirtualSlot::kind);
    return at != out->slots.end() ? *at : sema::VirtualSlot{rec.destructor, kind, false};
  };
  const auto declared = [&](EntityId k, const sema::VirtualSlot& slot) -> std::optional<sema::VirtualSlot> {
    const auto* r = record(k);
    if (!r) return std::nullopt;
    for (const sema::MemberDeclRec& m : r->members)
      if (m.is_virtual && !m.is_dtor && (!out || !m.is_consteval) && same_virtual_signature(m.entity, slot.function))
        return sema::VirtualSlot{m.entity, sema::VirtualSlotKind::function, m.is_pure};
    return std::nullopt;
  };
  // [class.virtual]/2: the final overrider of `slot`'s function for subobject `sub`, in this class.
  // A destructor's is always this class's.
  const auto final_overrider = [&](const Subobject& sub, const sema::VirtualSlot& slot)
      -> std::optional<std::pair<Subobject, sema::VirtualSlot>> {
    if (slot.kind != sema::VirtualSlotKind::function) return std::pair{Subobject{}, own_destructor(slot.kind)};
    std::vector<std::pair<const Node*, sema::VirtualSlot>> candidates;
    for (const Node& n : nodes)
      if (contains(n.subobject, sub))
        if (const auto d = declared(n.cls, slot)) candidates.emplace_back(&n, *d);
    std::vector<std::pair<const Node*, sema::VirtualSlot>> best;
    for (const auto& c : candidates)
      if (std::ranges::none_of(candidates, [&](const auto& u) {
            return u.first != c.first && contains(u.first->subobject, c.first->subobject);
          }))
        best.push_back(c);
    if (best.size() == 1) return std::pair{best.front().first->subobject, best.front().second};
    if (diags && !best.empty()) {
      const auto& source = items_->items[item];
      const u32 at = source.names.empty() ? 0 : source.names.front().offset;
      const NameId name = w_->entities.rec(slot.function).name;
      const QualType type = w_->types.class_type(cls);
      diags->push_back({{std::to_underlying(id(item)), at}, sema::diag_id(sema::Diag::ambiguous_final_overrider),
                        {{std::to_underlying(name), w_->ins.names.fp(name)}, {std::to_underlying(type), w_->types.fp(type)}}});
    }
    return std::nullopt;
  };
  if (!out) {
    // Only shared virtual subobjects can receive competing final overriders along different paths.
    for (const Node& n : nodes) {
      if (n.subobject.root == EntityId::none) continue;
      for (const auto& m : record(n.cls)->members) {
        if (m.is_virtual && !m.is_dtor &&
            !final_overrider(n.subobject, {m.entity, sema::VirtualSlotKind::function, m.is_pure})) return false;
      }
    }
    return true;
  }
  // The vcall entry of a virtual base's class for a slot's function (§3.2.3).
  const auto vcall_index = [&](EntityId v, const sema::VirtualSlot& slot) -> std::optional<u32> {
    const auto* d = dynamic_of(v);
    if (!d) return std::nullopt;
    for (u32 i = 0; i < d->vcalls.size(); ++i) {
      const auto& f = d->vcalls[i].function;
      const bool destructor = slot.kind != sema::VirtualSlotKind::function;
      if (destructor ? f.kind != sema::VirtualSlotKind::function
                     : f.kind == sema::VirtualSlotKind::function && same_virtual_signature(f.function, slot.function))
        return i;
    }
    return std::nullopt;
  };
  const auto vcall_overriders = [&](const Subobject& at, std::span<const sema::VcallEntry> entries,
                                    std::vector<Subobject>& into) {
    for (const sema::VcallEntry& e : entries) {
      Subobject allocating = at;
      allocating.path.insert(allocating.path.end(), e.path.begin(), e.path.end());
      auto overrider = final_overrider(allocating, e.function);
      if (!overrider) return false;
      into.push_back(std::move(overrider->first));
    }
    return true;
  };
  // A table for subobject `sub` of class `k`.
  const auto table = [&](const Subobject& sub, EntityId k) {
    sema::GroupTable t{sub, {}, {}, {}, {}, {}};
    const auto* d = dynamic_of(k);
    const auto& class_layout = record(k)->vbase_layout;
    const EntityId vcall_base = class_layout ? class_layout->primary_vcall_base : EntityId::none;
    const std::span<const sema::VirtualSlot> slots = d ? std::span<const sema::VirtualSlot>(d->slots) : std::span<const sema::VirtualSlot>{};
    for (u32 index = 0; index < slots.size(); ++index) {
      // The slot belongs to the subobject on this one's primary chain whose class introduced it.
      Subobject owner = sub;
      for (EntityId g = k;;) {
        const auto p = primary_of(g);
        const auto& g_layout = record(g)->vbase_layout;
        const EntityId virtual_primary = g_layout ? g_layout->primary_virtual : EntityId::none;
        const EntityId base = p ? record(g)->bases[*p].cls : virtual_primary;
        if (base == EntityId::none) break;
        const auto* bd = dynamic_of(base);
        if (!bd || index >= bd->slots.size()) break;
        if (p) owner.path.push_back(*p);
        else owner = {virtual_primary, {}};
        g = base;
      }
      auto overrider = final_overrider(owner, slots[index]);
      if (!overrider) return false;
      std::optional<u32> vcall;
      if (!nvcontains(overrider->first, owner)) {
        const EntityId root = owner.root == vcall_base && vcall_base != EntityId::none ? vcall_base : sub.root;
        if (root == EntityId::none) return false;
        vcall = vcall_index(root, slots[index]);
        if (!vcall) return false;
      }
      t.slots.push_back(overrider->second);
      t.overriders.push_back(std::move(overrider->first));
      t.vcalls.push_back(vcall);
    }
    if (sub.root != EntityId::none && sub.path.empty())
      if (const auto* vd = dynamic_of(sub.root); vd && !vcall_overriders(sub, vd->vcalls, t.vcall_overriders)) return false;
    if (vcall_base != EntityId::none &&
        !vcall_overriders({vcall_base, {}}, dynamic_of(vcall_base)->vcalls, t.primary_vcall_overriders)) return false;
    if (sub.root == EntityId::none && sub.path.empty()) out->primary_group = std::move(t);
    else out->group.push_back(std::move(t));
    return true;
  };
  // §2.5.2: after a table, its subobject's dynamic nonvirtual bases' tables in declaration order,
  // a primary base sharing its derived class's.
  const auto nonvirtual_tables = [&](this auto&& self, const Subobject& sub, EntityId k) -> bool {
    const auto* r = record(k);
    const auto shared = primary_of(k);
    for (u32 i = 0; i < r->bases.size(); ++i) {
      if (r->bases[i].virtual_ || !is_dynamic(r->bases[i].cls)) continue;
      Subobject next = sub;
      next.path.push_back(i);
      if (shared != i && !table(next, r->bases[i].cls)) return false;
      if (!self(next, r->bases[i].cls)) return false;
    }
    return true;
  };
  if (rec.vbase_layout && rec.vbase_layout->primary_vcall_base != EntityId::none &&
      !table(Subobject{}, cls)) return false;
  if (!nonvirtual_tables(Subobject{}, cls)) return false;
  for (EntityId v : shared_bases) {
    if (!is_dynamic(v)) continue;
    if (!table({v, {}}, v) || !nonvirtual_tables({v, {}}, v)) return false;
  }
  return vcall_overriders(Subobject{}, out->vcalls, out->vcall_overriders);
}

}  // namespace ycxx::parse
