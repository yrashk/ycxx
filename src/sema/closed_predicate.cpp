module ycxx.sema.closed_predicate;

import std;
import ycxx.ast;
import ycxx.interp;
import ycxx.ir;
import ycxx.irgen;

namespace ycxx::sema {
namespace {

struct PredicateFacts : irgen::TypeFacts {
  using TypeFacts::TypeFacts;
  static constexpr bool evaluating_constants = true;
  bool uses_local_scalar_array_layout(ast::QualType) const { return false; }
  bool uses_ordered_record_array(ast::QualType) const { return false; }
  ast::ConstId string_address(ast::ConstId) const { return ast::ConstId::none; }
  bool is_constexpr(ast::EntityId) const { return false; }
  bool is_main(ast::EntityId) const { return false; }
  std::optional<ast::u32> ellipsis_after(ast::EntityId) const { return std::nullopt; }
};

struct PredicateHost {
  bool needs_definition = false;

  interp::ready<interp::Callee> body(ast::EntityId) {
    needs_definition = true;
    return {{}};
  }
  interp::ready<std::optional<interp::GlobalVar>> global(ast::EntityId) {
    needs_definition = true;
    return {std::nullopt};
  }
  bool stop_requested() const { return false; }
};

}  // namespace

std::expected<ast::ConstId, PredicateError> evaluate_closed_integer(
    ast::Interners& in, const ast::Target& target, ast::Compatibility compatibility,
    ast::QualType result_type, ast::NodeId expression, ast::Loc begin) {
  const auto builtin = ast::builtin_of(in, result_type);
  if (!builtin || !ast::is_integral(*builtin) || result_type != ast::builtin(in, *builtin))
    return std::unexpected(PredicateError{begin, "expected an unqualified builtin integer type"});
  const auto width = in.ast.width(expression);
  const auto ret = in.intern(ast::Return{{expression, 0}}, width);
  ast::DeclSema decl{};
  decl.entity = ast::EntityId::none;
  decl.type = ast::function_type(in, result_type, {}, {.linkage = ast::LangLinkage::c});
  decl.params = in.intern_seq(std::span<const ast::ParamSema>{});
  decl.template_params = in.intern_seq(std::span<const ast::TemplateParamSema>{});
  const irgen::FunctionInput input{
      .decl = decl,
      .body = {.tree = ret,
               .locals = in.intern_seq(std::span<const ast::LocalRec>{}),
               .expansions = in.intern_seq(std::span<const ast::ExpansionRec>{}),
               .dependent_calls = in.intern_seq(std::span<const ast::u32>{}),
               .closures = in.intern_seq(std::span<const ast::ClosureDef>{})},
      .item = begin.item, .body_offset = begin.offset, .thunk = true, .compatibility = compatibility};
  PredicateFacts facts(in, target);
  const auto body = irgen::function_ir(in, input, facts);
  if (!body)
    return std::unexpected(PredicateError{{begin.item, body.error().at.value_or(begin.offset)}, body.error().message});

  PredicateHost host;
  const auto result = interp::evaluate(host, in, target, body->body, ast::EntityId::none, {},
      {.mode = interp::Mode::constant, .compatibility = compatibility}).run();
  if (result.status == interp::Outcome::Status::failed) {
    auto where = begin;
    if (!result.failure.stack.empty()) {
      const auto site = result.failure.stack.front();
      const auto node = ir::raw(site.node);
      if (site.function == ast::EntityId::none && node < body->debug.loc.size()) {
        const auto loc = body->debug.loc[node];
        if (loc.item == begin.item && loc.offset >= begin.offset && loc.offset - begin.offset < width) where = loc;
      }
    }
    return std::unexpected(PredicateError{where, host.needs_definition
        ? "the expression needs a function or object definition" : interp::message(result.failure)});
  }
  const bool predicate = *builtin == ast::Builtin::bool_;
  if (result.status != interp::Outcome::Status::value || result.values.size() != 1)
    return std::unexpected(PredicateError{begin, predicate ? "the evaluation did not produce a predicate value"
                                                          : "the evaluation did not produce an integer value"});
  const auto& value = result.values.front();
  if (value.kind != interp::Result::Kind::integer || value.type != result_type ||
      (predicate && (value.hi || value.bits > 1)))
    return std::unexpected(PredicateError{begin, predicate ? "the evaluation did not produce a bool value"
                                                          : "the evaluation produced the wrong integer type"});
  return ast::int_value(in, target, result_type, ast::Bits128{value.bits, value.hi});
}

std::expected<bool, PredicateError> evaluate_closed_predicate(
    ast::Interners& in, const ast::Target& target, ast::Compatibility compatibility,
    ast::NodeId predicate, ast::Loc begin) {
  const auto value = evaluate_closed_integer(in, target, compatibility, ast::builtin(in, ast::Builtin::bool_),
                                             predicate, begin);
  if (!value) return std::unexpected(value.error());
  return ast::int_bits(in, *value).lo != 0;
}

}  // namespace ycxx::sema
