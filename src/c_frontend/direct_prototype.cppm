// C23 function declarators with builtin and simple pointer parameters.
export module ycxx.c23.direct_prototype;

import std;
import ycxx.ast;
import ycxx.c23.builtin_specifiers;
import ycxx.lex;

export namespace ycxx::c23 {

struct ParameterDeclaration {
  ast::QualType object_type;
  ast::u32 begin;
  ast::u32 end;
  std::optional<ast::u32> name;
};

struct DirectPrototype {
  ast::QualType function_type;
  std::vector<ParameterDeclaration> parameters;
  ast::u32 next_token;
};

enum class PrototypeProblem {
  expected_open_paren,
  invalid_return_type,
  expected_parameter_type,
  unsupported_parameter_type,
  unsupported_parameter_declarator,
  invalid_void_parameter,
  repeated_parameter_name,
  expected_parameter_separator,
  expected_close_paren,
};

struct PrototypeError {
  ast::u32 token;
  PrototypeProblem problem;
  std::optional<ast::u32> prior_token;
};

using DirectPrototypeError = std::variant<BuiltinSpecifierError, PrototypeError>;

// The span begins at the opening parenthesis. Locations are region token indices beginning
// with `first_token`. The declaration parser owns the enclosing declarator and name binding.
std::expected<DirectPrototype, DirectPrototypeError> parse_direct_prototype(
    ast::Interners& in, ast::QualType return_type, ast::Compatibility compatibility,
    std::span<const lex::Tok> tokens, ast::u32 first_token);

}  // namespace ycxx::c23
