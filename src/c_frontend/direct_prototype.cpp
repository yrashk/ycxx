module ycxx.c23.direct_prototype;

import std;
import ycxx.ast;
import ycxx.c23.builtin_specifiers;
import ycxx.lex;

namespace ycxx::c23 {
namespace {

using ast::u32;
using lex::Tk;
using lex::Tok;

std::unexpected<DirectPrototypeError> failure(PrototypeProblem problem, u32 token,
                                             std::optional<u32> prior_token = std::nullopt) {
  return std::unexpected(DirectPrototypeError{PrototypeError{token, problem, prior_token}});
}

class PrototypeParser {
public:
  PrototypeParser(ast::Interners& in, std::span<const Tok> tokens, u32 first_token)
      : in_(in), tokens_(tokens), first_token_(first_token) {}

  std::expected<DirectPrototype, DirectPrototypeError> parse(ast::QualType ret, ast::Compatibility mode) {
    if (!take(Tk::l_paren)) return failure(PrototypeProblem::expected_open_paren, token());
    if (ast::is_array(in_, ret) || ast::is_function(in_, ret))
      return failure(PrototypeProblem::invalid_return_type, first_token_);

    std::vector<ParameterDeclaration> parameters;
    std::unordered_map<u32, u32> names;
    bool variadic = false;
    // Empty parentheses specify the same prototype as a sole void parameter (N3096
    // §6.7.6.3/9,13). An ellipsis is permitted with or without typed parameters (§6.7.6/1).
    while (kind() != Tk::r_paren) {
      if (take(Tk::ellipsis)) {
        variadic = true;
        break;
      }

      auto parameter = read_parameter();
      if (!parameter) return std::unexpected(parameter.error());
      if (kind() == Tk::l_square || kind() == Tk::l_paren)
        return failure(PrototypeProblem::unsupported_parameter_declarator, token());
      if (ast::is_void(in_, parameter->object_type)) {
        if (parameters.empty() && !parameter->name && ast::cv_of(parameter->object_type) == ast::Cv::none &&
            kind() == Tk::r_paren)
          break;
        return failure(PrototypeProblem::invalid_void_parameter, parameter->name.value_or(parameter->begin));
      }
      if (parameter->name) {
        const u32 name_token = *parameter->name;
        const auto [previous, unique] = names.emplace(tokens_[name_token - first_token_].payload, name_token);
        if (!unique) return failure(PrototypeProblem::repeated_parameter_name, name_token, previous->second);
      }
      parameters.push_back(*parameter);

      if (kind() == Tk::r_paren) break;
      if (!take(Tk::comma))
        return failure(PrototypeProblem::expected_parameter_separator, token());
      if (kind() == Tk::r_paren) return failure(PrototypeProblem::expected_parameter_type, token());
    }
    if (!take(Tk::r_paren)) return failure(PrototypeProblem::expected_close_paren, token());

    // N3096 §6.7.6.3/4,14 (N3220 §6.7.7.4/4,14). Parameter object types keep their
    // qualifiers. The shared constructor drops top-level qualifier bits from the function's
    // parameter types. Clang retains return cv in the function type for compatibility tests.
    ret = in_.canonical(ret);
    if (mode != ast::Compatibility::clang) ret = ast::without_cv(ret);
    std::vector<ast::QualType> parameter_types;
    parameter_types.reserve(parameters.size());
    for (const auto& parameter : parameters) parameter_types.push_back(parameter.object_type);
    const auto type = ast::function_type(in_, ret, parameter_types, {.variadic = variadic,
                                                                  .linkage = ast::LangLinkage::c});
    return DirectPrototype{type, std::move(parameters), token()};
  }

private:
  Tk kind() const { return pos_ < tokens_.size() ? tokens_[pos_].kind : Tk::eof; }
  u32 token() const { return first_token_ + pos_; }

  bool take(Tk k) {
    if (kind() != k) return false;
    ++pos_;
    return true;
  }

  std::expected<ParameterDeclaration, DirectPrototypeError> read_parameter() {
    const u32 begin = token();
    BuiltinSpecifiers specifiers;
    while (specifiers.add(kind(), token())) ++pos_;
    auto base = specifiers.resolve(in_);
    if (!base) return std::expected<ParameterDeclaration, DirectPrototypeError>(std::unexpect, base.error());
    if (!*base) {
      const auto problem = kind() == Tk::eof || kind() == Tk::comma || kind() == Tk::r_paren
          ? PrototypeProblem::expected_parameter_type : PrototypeProblem::unsupported_parameter_type;
      return failure(problem, token());
    }

    auto type = **base;
    while (take(Tk::star)) {
      type = ast::pointer_to(in_, type);
      while (kind() == Tk::kw_const || kind() == Tk::kw_volatile) {
        type = ast::with_cv(type, kind() == Tk::kw_const ? ast::Cv::const_ : ast::Cv::volatile_);
        ++pos_;
      }
    }

    std::optional<u32> name;
    if (take(Tk::identifier)) name = token() - 1;
    return ParameterDeclaration{type, begin, token(), name};
  }

  ast::Interners& in_;
  std::span<const Tok> tokens_;
  u32 first_token_;
  u32 pos_ = 0;
};

}  // namespace

std::expected<DirectPrototype, DirectPrototypeError> parse_direct_prototype(
    ast::Interners& in, ast::QualType return_type, ast::Compatibility compatibility,
    std::span<const Tok> tokens, u32 first_token) {
  return PrototypeParser(in, tokens, first_token).parse(return_type, compatibility);
}

}  // namespace ycxx::c23
