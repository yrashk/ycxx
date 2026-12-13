module ycxx.sema.query;

import std;
import ycxx.ast;
import ycxx.json;
import ycxx.json.schema;
import ycxx.sema;

namespace ycxx::sema::query {
namespace {

template <class Node>
bool is_kind(const ast::Red& node) {
  return node.is<Node>();
}

bool is_call(const ast::Red& node) {
  return node.is<ast::Call>() || node.is<ast::MemberCall>() || node.is<ast::VirtualMemberCall>() ||
         node.is<ast::ImmediateVirtualCall>() || node.is<ast::AssignmentCall>();
}

struct NodeKind {
  std::string_view name;
  bool (*matches)(const ast::Red&);
};

constexpr NodeKind kinds[] = {
    {"break", is_kind<ast::Break>},
    {"call", is_call},
    {"compound", is_kind<ast::Compound>},
    {"conditional", is_kind<ast::Conditional>},
    {"continue", is_kind<ast::Continue>},
    {"declaration-statement", is_kind<ast::DeclStmt>},
    {"do", is_kind<ast::Do>},
    {"expression-statement", is_kind<ast::ExprStmt>},
    {"for", is_kind<ast::For>},
    {"if", [](const ast::Red& node) { return node.is<ast::If>() || node.is<ast::IfConsteval>(); }},
    {"literal", is_kind<ast::Literal>},
    {"return", is_kind<ast::Return>},
    {"switch", is_kind<ast::Switch>},
    {"throw", is_kind<ast::Throw>},
    {"while", is_kind<ast::While>},
};

ast::EntityId callee(const World& world, const ast::Red& node) {
  if (node.is<ast::Call>()) return node.get<ast::Call>().function;
  if (node.is<ast::MemberCall>()) return node.get<ast::MemberCall>().function;
  if (node.is<ast::ImmediateVirtualCall>()) return node.get<ast::ImmediateVirtualCall>().function;
  if (node.is<ast::AssignmentCall>()) return node.get<ast::AssignmentCall>().function;
  if (node.is<ast::VirtualMemberCall>()) {
    const auto selections = world.ins.seqs.elements(node.get<ast::VirtualMemberCall>().selection);
    if (!selections.empty()) return selections.front().function;
  }
  return ast::EntityId::none;
}

bool qualified_name_matches(const World& world, ast::EntityId entity, std::string_view name) {
  while (entity != ast::EntityId::none) {
    const auto* record = world.entities.find(entity);
    if (!record) return false;
    const auto component = world.ins.names.spelling(record->name);
    if (component.empty() || !name.ends_with(component)) return false;
    name.remove_suffix(component.size());
    entity = record->scope;
    if (entity == ast::EntityId::none) return name.empty() || name == "::";
    if (!name.ends_with("::")) return false;
    name.remove_suffix(2);
  }
  return false;
}

}  // namespace

const json::Json& Query::schema() {
  static const json::Json schema = [] {
    json::Array names;
    for (const auto& kind : kinds) names.emplace_back(std::string(kind.name));
    const json::Json nested = json::Object{{"$ref", "#/$defs/query"}};
    const json::Json list = json::Object{{"type", "array"}, {"minItems", 1}, {"items", nested}};
    const json::Json query = json::Object{
        {"type", "object"},
        {"minProperties", 1},
        {"maxProperties", 1},
        {"additionalProperties", false},
        {"properties", json::Object{
            {"kind", json::Object{{"enum", std::move(names)}}},
            {"callee", json::Object{{"type", "string"}, {"minLength", 1}}},
            {"all", list},
            {"any", list},
            {"not", nested},
            {"parent", nested},
            {"ancestor", nested},
            {"child", nested},
            {"descendant", nested},
        }},
    };
    return json::Json(json::Object{
        {"$schema", "https://json-schema.org/draft/2020-12/schema"},
        {"$ref", "#/$defs/query"},
        {"$defs", json::Object{{"query", query}}},
    });
  }();
  return schema;
}

std::expected<Query, json::SchemaError> Query::compile(const json::Json& value) {
  if (auto validated = json::validate(value, schema()); !validated)
    return std::unexpected(std::move(validated.error()));
  return Query(lower(value));
}

Query::Predicate Query::lower(const json::Json& value) {
  const auto& [op, operand] = value.object()->front();
  if (op == "kind") {
    const auto kind = std::ranges::find(kinds, *operand.string(), &NodeKind::name);
    return {.op = Op::kind, .is_kind = kind->matches};
  }
  if (op == "callee") return {.op = Op::callee, .name = *operand.string()};
  if (op == "all" || op == "any") {
    Predicate result{.op = op == "all" ? Op::all : Op::any};
    result.operands.reserve(operand.array()->size());
    for (const auto& element : *operand.array()) result.operands.push_back(lower(element));
    return result;
  }
  using Relation = std::pair<std::string_view, Op>;
  constexpr Relation relations[] = {
      {"not", Op::not_}, {"parent", Op::parent}, {"ancestor", Op::ancestor},
      {"child", Op::child}, {"descendant", Op::descendant},
  };
  const auto relation = std::ranges::find(relations, op, &Relation::first);
  return {.op = relation->second, .operands = {lower(operand)}};
}

bool Query::Predicate::matches(const World& world, const ast::Red& node) const {
  auto on_node = [&](const Predicate& operand) { return operand.matches(world, node); };
  switch (op) {
    case Op::kind: return is_kind(node);
    case Op::callee: return qualified_name_matches(world, callee(world, node), name);
    case Op::all: return std::ranges::all_of(operands, on_node);
    case Op::any: return std::ranges::any_of(operands, on_node);
    case Op::not_: return !on_node(operands.front());
    case Op::parent:
      return node.parent() && operands.front().matches(world, *node.parent());
    case Op::ancestor:
      for (auto ancestor = node.parent(); ancestor; ancestor = ancestor->parent())
        if (operands.front().matches(world, *ancestor)) return true;
      return false;
    case Op::child:
    case Op::descendant: {
      bool found = false;
      auto visit = [&](this const auto& self, const ast::Red& child) -> void {
        if (found) return;
        found = operands.front().matches(world, child);
        if (!found && op == Op::descendant) child.for_each_child(self);
      };
      node.for_each_child(visit);
      return found;
    }
  }
  std::unreachable();
}

std::vector<Match> Query::find(const World& world, const ast::Red& root) const {
  std::vector<Match> results;
  auto visit = [&](this const auto& self, const ast::Red& node) -> void {
    if (predicate_.matches(world, node)) results.push_back({node.id(), node.offset(), node.end()});
    node.for_each_child(self);
  };
  visit(root);
  return results;
}

}  // namespace ycxx::sema::query
