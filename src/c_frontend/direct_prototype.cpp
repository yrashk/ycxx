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

struct ParameterBinding {
  u32 token;
  ast::QualType type;
};

bool restrict_qualifier(Tk kind) {
  return kind == Tk::kw_restrict || kind == Tk::kw___restrict || kind == Tk::kw___restrict__;
}

class PrototypeParser {
public:
  PrototypeParser(ast::Interners& in, std::span<const Tok> tokens, u32 first_token,
                  std::optional<LookupPrototypeTypedef> lookup_typedef)
      : in_(in), tokens_(tokens), first_token_(first_token), lookup_typedef_(lookup_typedef) {}

  std::expected<DirectPrototype, DirectPrototypeError> parse(ast::QualType ret, ast::Compatibility mode) {
    if (!take(Tk::l_paren)) return failure(PrototypeProblem::expected_open_paren, token());
    if (ast::is_array(in_, ret) || ast::is_function(in_, ret))
      return failure(PrototypeProblem::invalid_return_type, first_token_);

    std::vector<ParameterDeclaration> parameters;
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
        if (parameters.empty() && !parameter->name && ast::cv_of(in_.canonical(parameter->object_type)) == ast::Cv::none &&
            kind() == Tk::r_paren)
          break;
        return failure(PrototypeProblem::invalid_void_parameter, parameter->name.value_or(parameter->begin));
      }
      if (parameter->name) {
        const u32 name_token = *parameter->name;
        const auto [previous, unique] = names_.emplace(tokens_[name_token - first_token_].payload,
                                                     ParameterBinding{name_token, parameter->object_type});
        if (!unique) return failure(PrototypeProblem::repeated_parameter_name, name_token, previous->second.token);
      }
      parameters.push_back(*parameter);

      if (kind() == Tk::r_paren) break;
      if (!take(Tk::comma))
        return failure(PrototypeProblem::expected_parameter_separator, token());
      if (kind() == Tk::r_paren) return failure(PrototypeProblem::expected_parameter_type, token());
    }
    if (!take(Tk::r_paren)) return failure(PrototypeProblem::expected_close_paren, token());

    if (kind() == Tk::l_brace) {
      for (const auto& parameter : parameters) {
        if (!parameter.array) continue;
        const auto at = parameter.array->bound_token;
        const auto bound = tokens_[at - first_token_].kind;
        // Neither omitted nor literal bounds require evaluation on entry.
        if (bound == Tk::r_square || bound == Tk::int_lit) continue;
        if (bound == Tk::star)
          return failure(PrototypeProblem::star_array_parameter_definition, at);
        return failure(PrototypeProblem::unsupported_array_parameter_definition, parameter.array->open);
      }
    }

    // N3096 §6.7.6.3/4,14 (N3220 §6.7.7.4/4,14). Parameter object types keep their
    // qualifiers and alias spelling. Canonicalize before the shared constructor drops
    // top-level cv, including qualifiers supplied by a typedef. Clang retains return cv.
    ret = in_.canonical(ret);
    if (mode != ast::Compatibility::clang) ret = ast::without_cv(ret);
    std::vector<ast::QualType> parameter_types;
    parameter_types.reserve(parameters.size());
    for (const auto& parameter : parameters) parameter_types.push_back(in_.canonical(parameter.object_type));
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

  std::expected<ParameterArray, DirectPrototypeError> read_array(ast::QualType& adjusted) {
    const u32 open = token();
    ++pos_;  // [
    // N3096 §§6.7.3, 6.7.6.3/6. Bracket qualifiers apply to the
    // adjusted pointer object, independently of its element type.
    while (take(Tk::kw_const)) adjusted = ast::with_cv(adjusted, ast::Cv::const_);
    const auto bound_token = token();
    std::optional<u32> bound;
    if (kind() == Tk::identifier) {
      // Only completed earlier declarators introduce names at this point
      // (N3096 and N3220 §6.2.1/4,7).
      const auto prior = names_.find(tokens_[pos_].payload);
      if (prior == names_.end()) return failure(PrototypeProblem::unknown_array_bound_parameter, token());
      if (in_.canonical(prior->second.type) != ast::builtin(in_, ast::Builtin::int_))
        return failure(PrototypeProblem::unsupported_array_bound_parameter_type, token(), prior->second.token);
      bound = prior->second.token;
      ++pos_;
    } else if (kind() == Tk::int_lit) {
      // The translation unit owns the literal table and target. Keep the
      // written token in the range for validation before binding the name.
      ++pos_;
    } else if (kind() == Tk::kw_static || kind() == Tk::kw_volatile || restrict_qualifier(kind())) {
      return failure(PrototypeProblem::unsupported_parameter_declarator, token());
    } else {
      take(Tk::star);
    }
    if (take(Tk::r_square)) return ParameterArray{open, bound_token, bound};
    if (kind() == Tk::eof || kind() == Tk::r_paren || kind() == Tk::comma || kind() == Tk::semi)
      return failure(PrototypeProblem::expected_array_close_bracket, token());
    return failure(PrototypeProblem::unsupported_array_bound, token());
  }

  std::expected<ParameterDeclaration, DirectPrototypeError> read_parameter() {
    const u32 begin = token();
    BuiltinSpecifiers specifiers;
    // A completed parameter hides an outer typedef for the rest of the
    // prototype (N3096 and N3220 §6.2.1/4,7).
    while (!(kind() == Tk::identifier && names_.contains(tokens_[pos_].payload)) &&
           specifiers.add(kind(), token(), lookup_typedef_)) ++pos_;
    auto base = specifiers.resolve(in_);
    if (!base) return std::expected<ParameterDeclaration, DirectPrototypeError>(std::unexpect, base.error());
    if (!*base) {
      const auto problem = kind() == Tk::eof || kind() == Tk::comma || kind() == Tk::r_paren
          ? PrototypeProblem::expected_parameter_type : PrototypeProblem::unsupported_parameter_type;
      return failure(problem, token());
    }

    auto type = **base;
    if (ast::is_array(in_, type) && kind() == Tk::star)
      return failure(PrototypeProblem::unsupported_parameter_declarator, token());
    while (take(Tk::star)) type = pointer_after_star(in_, type, tokens_, pos_);

    std::optional<u32> name;
    if (take(Tk::identifier)) name = token() - 1;
    if (kind() == Tk::l_square) {
      const auto element = ast::builtin_of(in_, type);
      const bool pointer_element = ast::is_pointer(in_, type) && ast::builtin_of(in_, ast::pointee_of(in_, type));
      if (!element && !pointer_element) return failure(PrototypeProblem::unsupported_parameter_declarator, token());
      if (element == ast::Builtin::void_) return failure(PrototypeProblem::invalid_array_element_type, token());
      // No admitted bound needs evaluation. Retain its spelling separately
      // and apply the shared parameter adjustment to the qualified element
      // (N3096 §§6.7.6.2/4–5, 6.7.6.3/6, N3220 §§6.7.7.3/4–5, 6.7.7.4/6).
      const auto unbounded = in_.intern_type(ast::TArray{type, ast::ConstId::none});
      auto adjusted = ast::adjust_parameter(in_, unbounded);
      // Adjustment uses the canonical array. Keep the written element
      // alias on the parameter object just as for a pointer declarator.
      if (in_.canonical(type) != type) adjusted = ast::pointer_to(in_, type);
      const auto array = read_array(adjusted);
      if (!array) return std::expected<ParameterDeclaration, DirectPrototypeError>(std::unexpect, array.error());
      return ParameterDeclaration{adjusted, begin, token(), name, *array};
    }
    // N3096 §§6.7.3, 6.7.6.3/6. A typedef can supply the array
    // without written brackets. Canonical adjustment keeps element cv.
    if (ast::is_array(in_, type)) type = ast::adjust_parameter(in_, type);
    return ParameterDeclaration{type, begin, token(), name};
  }

  ast::Interners& in_;
  std::span<const Tok> tokens_;
  u32 first_token_;
  std::optional<LookupPrototypeTypedef> lookup_typedef_;
  std::unordered_map<u32, ParameterBinding> names_;
  u32 pos_ = 0;
};

}  // namespace

std::expected<DirectPrototype, DirectPrototypeError> parse_direct_prototype(
    ast::Interners& in, ast::QualType return_type, ast::Compatibility compatibility,
    std::span<const Tok> tokens, u32 first_token, std::optional<LookupPrototypeTypedef> lookup_typedef) {
  return PrototypeParser(in, tokens, first_token, lookup_typedef).parse(return_type, compatibility);
}

}  // namespace ycxx::c23
