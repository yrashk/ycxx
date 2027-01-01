// C23 function declarators with builtin, pointer and adjusted array parameters.
export module ycxx.c23.direct_prototype;

import std;
import ycxx.ast;
import ycxx.c23.builtin_specifiers;
import ycxx.lex;

export namespace ycxx::c23 {

struct ParameterArray {
  ast::u32 open, close;
  ast::u32 bound_token;  // after bracket qualifiers, at ] when omitted
  // The declaration token of the earlier parameter used as a bound, if named.
  std::optional<ast::u32> bound_parameter;
  // N3096 §6.7.6.3/6. A minimum on each argument, outside the
  // adjusted pointer type and the function signature.
  std::optional<ast::u32> static_token = std::nullopt;
};

struct PrototypeTypedefUse {
  ast::u32 use_token;
  ast::u32 declaration_token;
};

using PrototypeStructTagUse = PrototypeTypedefUse;

struct GroupedCallbackDeclarator {
  ast::u32 open, star, prototype_open;
};

// Recognize a single grouped star followed by a function suffix. Token
// indices are relative to the supplied span. Leave (*p)[n] to row parsing.
struct GroupedFunctionPointer {
  ast::u32 prototype_open;
  std::optional<ast::u32> name;
  std::optional<ast::u32> restricted;
  ast::Cv qualifiers;
};
std::optional<GroupedFunctionPointer> grouped_function_pointer(std::span<const lex::Tok> tokens, ast::u32 pos,
                                                               bool allow_table = false);

struct ParameterDeclaration {
  ast::QualType object_type;
  ast::u32 begin;
  ast::u32 end;
  std::optional<ast::u32> name;
  std::optional<ParameterArray> array = std::nullopt;
  std::optional<PrototypeStructTagUse> struct_tag = std::nullopt;
  std::vector<ast::u32> restrict_tokens{};
  std::optional<PrototypeTypedefUse> record_typedef{};
  std::optional<GroupedCallbackDeclarator> callback{};
  std::vector<ParameterDeclaration> callback_parameters{};
  std::optional<PrototypeTypedefUse> enum_typedef{};
  // The alias before target-specific C parameter adjustment.
  std::optional<ast::QualType> written_va_list{};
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
  unsupported_va_list_parameter,
  unknown_parameter_struct_tag,
  unsupported_parameter_declarator,
  unsupported_parameter_restrict,
  unsupported_restrict_parameter_definition,
  restricted_callback_pointer,
  unsupported_callback_signature,
  unsupported_callback_parameter_definition,
  unsupported_record_value_parameter_definition,
  invalid_array_element_type,
  unsupported_array_bound,
  invalid_array_bound,
  array_bound_too_large,
  unknown_array_bound_parameter,
  unsupported_array_bound_parameter_type,
  expected_static_array_bound,
  expected_array_close_bracket,
  unsupported_array_parameter_definition,
  star_array_parameter_definition,
  invalid_void_parameter,
  repeated_parameter_name,
  expected_parameter_separator,
  expected_close_paren,
  incomplete_record_value_parameter_definition,
  unsupported_enum_pointer_parameter_definition,
};

struct PrototypeError {
  ast::u32 token;
  PrototypeProblem problem;
  std::optional<ast::u32> prior_token;
};

using DirectPrototypeError = std::variant<BuiltinSpecifierError, PrototypeError>;
using LookupPrototypeTypedef = LookupTypedef;
// Query the ordinary declaration only after prototype-scope lookup
// accepted this spelling as a nominal typedef.
using NominalTypedefSite = std::function_ref<std::optional<ast::u32>(ast::u32)>;

struct PrototypeStructBinding {
  ast::QualType type;
  ast::u32 declaration_token;
};
using LookupPrototypeStruct = std::function_ref<std::optional<PrototypeStructBinding>(ast::u32)>;

// N3096 §6.7.6.3/6. Array parameters lose their outer extent, but a
// pointer to a row keeps all dimensions. Only earlier parameters are in scope.
enum class ParameterRowForm { adjusted, complete };
using ResolveParameterRows = std::function_ref<std::expected<ast::QualType, PrototypeError>(
    ast::QualType, std::span<const ParameterArray>, std::span<const ParameterDeclaration>, ParameterRowForm)>;

// A direct function can have callback parameters and can itself
// return a callback. Ordinary pointer and typedef suffixes cannot.
enum class PrototypeForm { ordinary, direct, returning_callback };

// The span begins at the opening parenthesis. Locations are region token indices beginning
// with `first_token`. The declaration parser supplies the visible typedef and tag scopes by token.
std::expected<DirectPrototype, DirectPrototypeError> parse_direct_prototype(
    ast::Interners& in, ast::QualType return_type, ast::Compatibility compatibility,
    std::span<const lex::Tok> tokens, ast::u32 first_token,
    std::optional<LookupPrototypeTypedef> lookup_typedef = std::nullopt,
    std::optional<ResolveParameterRows> resolve_rows = std::nullopt,
    std::optional<LookupPrototypeStruct> lookup_struct = std::nullopt,
    PrototypeForm form = PrototypeForm::ordinary,
    std::optional<NominalTypedefSite> nominal_typedef_site = std::nullopt,
    std::optional<ast::QualType> builtin_va_list = std::nullopt);

}  // namespace ycxx::c23
