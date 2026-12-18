export module ycxx.sema.closed_predicate;

import std;
import ycxx.ast;

export namespace ycxx::sema {

struct PredicateError {
  ast::Loc where;
  std::string message;
};

// The caller checks constant-expression eligibility and freezes a bool prvalue in `in`.
// `begin.offset` is the first predicate token's absolute offset within `begin.item`.
// This evaluation has no enclosing locals or definitions to supply to the interpreter.
std::expected<bool, PredicateError> evaluate_closed_predicate(
    ast::Interners& in, const ast::Target& target, ast::Compatibility compatibility,
    ast::NodeId predicate, ast::Loc begin);

}  // namespace ycxx::sema
