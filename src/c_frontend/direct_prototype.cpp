module ycxx.c23.direct_prototype;

import std;
import ycxx.ast;
import ycxx.c23.builtin_specifiers;
import ycxx.c23.function_declarations;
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

enum class PrototypeContext { ordinary, direct_declaration, callback };

class PrototypeParser {
public:
  PrototypeParser(ast::Interners& in, std::span<const Tok> tokens, u32 first_token,
                  std::optional<LookupPrototypeTypedef> lookup_typedef,
                  std::optional<ResolveParameterRows> resolve_rows,
                  std::optional<LookupPrototypeStruct> lookup_struct, PrototypeContext context,
                  std::optional<NominalTypedefSite> nominal_typedef_site,
                  std::optional<ast::QualType> builtin_va_list)
      : in_(in), tokens_(tokens), first_token_(first_token), lookup_typedef_(lookup_typedef),
        resolve_rows_(resolve_rows), lookup_struct_(lookup_struct), context_(context),
        nominal_typedef_site_(nominal_typedef_site), builtin_va_list_(builtin_va_list) {}

  std::expected<DirectPrototype, DirectPrototypeError> parse(ast::QualType ret, ast::Compatibility mode,
                                                               bool returns_callback = false) {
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

      auto parameter = read_parameter(parameters, mode);
      if (!parameter) return std::expected<DirectPrototype, DirectPrototypeError>(std::unexpect, parameter.error());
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
      parameters.push_back(std::move(*parameter));

      if (kind() == Tk::r_paren) break;
      if (!take(Tk::comma))
        return failure(PrototypeProblem::expected_parameter_separator, token());
      if (kind() == Tk::r_paren) return failure(PrototypeProblem::expected_parameter_type, token());
    }
    if (!take(Tk::r_paren)) return failure(PrototypeProblem::expected_close_paren, token());

    // N3096 §§6.2.1, 6.7.6.1, 6.7.6.3. In (*pick(int n))(int),
    // the two function derivations have separate prototype scopes.
    // Only pick owns the subsequent body (§6.9.1/9 and fn 206).
    if (returns_callback) {
      if (!take(Tk::r_paren)) return failure(PrototypeProblem::expected_close_paren, token());
      const auto open = token();
      const auto child = callback_prototype(pos_, ret, mode, lookup_typedef_);
      if (!child) return std::unexpected(child.error());
      if (in_.types.get<ast::TFunction>(child->function_type).variadic)
        return failure(PrototypeProblem::unsupported_callback_signature, open);
      ret = ast::pointer_to(in_, child->function_type);
    }
    const bool definition = context_ != PrototypeContext::callback && kind() == Tk::l_brace;
    if (definition || variadic) {
      for (const auto& parameter : parameters) {
        if (parameter.written_va_list)
          return failure(PrototypeProblem::unsupported_va_list_parameter, parameter.begin);
        if (!definition) continue;
        if (!parameter.array) continue;
        const auto at = parameter.array->bound_token;
        const auto bound = tokens_[at - first_token_].kind;
        // The translation unit validates fixed expressions before binding
        // the function. Variable bounds would require entry evaluation.
        if (!parameter.array->bound_parameter && bound != Tk::star) continue;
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

  std::expected<ParameterArray, DirectPrototypeError> read_array(ast::Cv& qualifiers) {
    const u32 open = token();
    ++pos_;  // [
    // N3096 §§6.7.3, 6.7.6.3/6. Bracket qualifiers apply to the
    // adjusted pointer object, independently of its element type.
    // One qualifier list can precede or follow static (N3096
    // §6.7.6.2). The bound still goes through normal extent checks.
    std::optional<u32> minimum;
    if (take(Tk::kw_static)) minimum = token() - 1;
    while (take(Tk::kw_const)) qualifiers = ast::Cv::const_;
    if (!minimum && take(Tk::kw_static)) minimum = token() - 1;
    if (minimum && (kind() == Tk::r_square ||
                    (kind() == Tk::star && pos_ + 1 < tokens_.size() && tokens_[pos_ + 1].kind == Tk::r_square)))
      return failure(PrototypeProblem::expected_static_array_bound, token());
    const auto bound_token = token();
    std::optional<u32> bound;
    // A function-like builtin can start an integer constant expression.
    // Keep the whole bound for evaluation in the current prototype scope.
    const bool invocation = resolve_rows_ && pos_ + 1 < tokens_.size() && tokens_[pos_ + 1].kind == Tk::l_paren;
    // An outer name can begin a fixed bound. The row evaluator resolves
    // it after installing the earlier parameters in prototype scope.
    if (kind() == Tk::identifier && !invocation &&
        (!resolve_rows_ || names_.contains(tokens_[pos_].payload))) {
      // Only completed earlier declarators introduce names at this point
      // (N3096 and N3220 §6.2.1/4,7).
      const auto prior = names_.find(tokens_[pos_].payload);
      if (prior == names_.end()) return failure(PrototypeProblem::unknown_array_bound_parameter, token());
      if (minimum) return failure(PrototypeProblem::unsupported_array_bound, token());
      if (in_.canonical(prior->second.type) != ast::builtin(in_, ast::Builtin::int_))
        return failure(PrototypeProblem::unsupported_array_bound_parameter_type, token(), prior->second.token);
      bound = prior->second.token;
      ++pos_;
    } else if (kind() == Tk::kw_static || kind() == Tk::kw_const || kind() == Tk::kw_volatile ||
               restrict_qualifier(kind())) {
      return failure(PrototypeProblem::unsupported_parameter_declarator, token());
    } else {
      // Keep the whole expression for target-aware constant evaluation.
      if (!take(Tk::star) && !scan_array_bound(tokens_, pos_))
        return failure(PrototypeProblem::expected_array_close_bracket, token());
    }
    if (take(Tk::r_square)) return ParameterArray{open, token() - 1, bound_token, bound, minimum};
    if (kind() == Tk::eof || kind() == Tk::r_paren || kind() == Tk::comma || kind() == Tk::semi)
      return failure(PrototypeProblem::expected_array_close_bracket, token());
    return failure(PrototypeProblem::unsupported_array_bound, token());
  }

  std::expected<DirectPrototype, DirectPrototypeError> callback_prototype(
      u32 offset, ast::QualType ret, ast::Compatibility mode,
      std::optional<LookupPrototypeTypedef> lookup) {
    const auto prototype_open = first_token_ + offset;
    PrototypeParser nested(in_, tokens_.subspan(offset), prototype_open,
                           lookup, std::nullopt, std::nullopt,
                           PrototypeContext::callback, nominal_typedef_site_, builtin_va_list_);
    auto prototype = nested.parse(ret, mode);
    if (!prototype) return prototype;
    if (!supported_scalar_prototype(in_, prototype->function_type))
      return failure(PrototypeProblem::unsupported_callback_signature, prototype_open);
    pos_ = prototype->next_token - first_token_;
    return prototype;
  }

  std::expected<ParameterDeclaration, DirectPrototypeError> read_grouped_callback(
      u32 begin, ast::QualType ret, ast::Compatibility mode, const GroupedFunctionPointer& group) {
    if (group.restricted)
      return failure(PrototypeProblem::restricted_callback_pointer, first_token_ + *group.restricted);
    const auto open = token();
    const auto name = group.name.transform([&](u32 n) { return first_token_ + n; });
    return read_callback(begin, ret, mode, name, group.prototype_open, group.qualifiers,
                         GroupedCallbackDeclarator{open, open + 1, first_token_ + group.prototype_open});
  }

  std::expected<ParameterDeclaration, DirectPrototypeError> read_callback(
      u32 begin, ast::QualType ret, ast::Compatibility mode, std::optional<u32> name,
      u32 offset, ast::Cv qualifiers = ast::Cv::none, std::optional<GroupedCallbackDeclarator> group = std::nullopt) {
    // N3096 §6.2.1/4,7. A fresh duplicate-name table belongs to the
    // child. Earlier outer formals hide typedefs, but the callback name
    // itself enters scope only after the whole declarator.
    const auto visible_typedef = [&](u32 use) -> std::optional<ast::QualType> {
      if (!lookup_typedef_ || names_.contains(tokens_[use - first_token_].payload)) return std::nullopt;
      return (*lookup_typedef_)(use);
    };
    auto prototype = callback_prototype(offset, ret, mode, LookupPrototypeTypedef{visible_typedef});
    if (!prototype) return std::unexpected(prototype.error());

    // N3096 §6.7.6.3/7,14. A function parameter adjusts to a pointer.
    // Only an explicit grouped star can qualify the pointer object.
    const auto object = group ? ast::pointer_to(in_, prototype->function_type, qualifiers)
                              : ast::adjust_parameter(in_, prototype->function_type);
    return std::expected<ParameterDeclaration, DirectPrototypeError>(
        std::in_place, object, begin, token(), name, std::nullopt, std::nullopt, std::vector<u32>{}, std::nullopt, group,
        std::move(prototype->parameters));
  }

  std::expected<ParameterDeclaration, DirectPrototypeError> read_parameter(
      std::span<const ParameterDeclaration> earlier, ast::Compatibility mode) {
    using Result = std::expected<ParameterDeclaration, DirectPrototypeError>;
    const u32 begin = token();
    BuiltinSpecifiers specifiers;
    // A completed parameter hides an outer typedef for the rest of the
    // prototype (N3096 and N3220 §6.2.1/4,7).
    std::optional<u32> alias_site;
    while (!(kind() == Tk::identifier && names_.contains(tokens_[pos_].payload)) &&
           specifiers.add(kind(), token(), lookup_typedef_)) {
      if (kind() == Tk::identifier) alias_site = token();
      ++pos_;
    }
    if (restrict_qualifier(kind())) return failure(PrototypeProblem::unsupported_parameter_restrict, token());
    auto base = specifiers.resolve(in_);
    if (!base) return Result(std::unexpect, base.error());
    std::optional<PrototypeStructTagUse> struct_tag;
    // N3096 §§6.2.1/4, 6.2.3/1, 6.7.2.3/12–13. Ordinary names do
    // not hide tags. A first use here would introduce a prototype-scope
    // tag, so only look up tags already visible at this declaration.
    const bool enum_tag = kind() == Tk::kw_enum && context_ == PrototypeContext::direct_declaration;
    if (enum_tag || kind() == Tk::kw_struct || kind() == Tk::kw_union) {
      const bool union_tag = kind() == Tk::kw_union;
      if (context_ == PrototypeContext::callback)
        return failure(PrototypeProblem::unsupported_callback_signature, token());
      if (*base)
        return Result(std::unexpect, BuiltinSpecifierError{token(), BuiltinSpecifierProblem::incompatible});
      ++pos_;
      const auto use = token();
      if (!take(Tk::identifier)) return failure(PrototypeProblem::unsupported_parameter_type, use);
      const auto tag = lookup_struct_ ? (*lookup_struct_)(use) : std::nullopt;
      if (!tag && (union_tag || enum_tag)) return failure(PrototypeProblem::unsupported_parameter_type, use - 1);
      if (!tag) return failure(PrototypeProblem::unknown_parameter_struct_tag, use);
      while (kind() == Tk::kw_const || kind() == Tk::kw_volatile) {
        specifiers.add(kind(), token());
        ++pos_;
      }
      if (restrict_qualifier(kind())) return failure(PrototypeProblem::unsupported_parameter_restrict, token());
      if (specifiers.add(kind(), token()))
        return Result(std::unexpect, BuiltinSpecifierError{token(), BuiltinSpecifierProblem::incompatible});
      // Direct enum tags are admitted by value. A union may
      // additionally appear as the referent of a pointer.
      if ((enum_tag || (union_tag && kind() != Tk::star)) &&
          (context_ != PrototypeContext::direct_declaration ||
           (kind() != Tk::identifier && kind() != Tk::comma && kind() != Tk::r_paren)))
        return failure(PrototypeProblem::unsupported_parameter_declarator, token(), tag->declaration_token);
      *base = in_.qualified(tag->type, specifiers.qualifiers());
      if (!enum_tag) struct_tag = PrototypeStructTagUse{use, tag->declaration_token};
    }
    if (!*base) {
      const auto problem = kind() == Tk::eof || kind() == Tk::comma || kind() == Tk::r_paren
          ? PrototypeProblem::expected_parameter_type : PrototypeProblem::unsupported_parameter_type;
      return failure(problem, token());
    }

    auto type = **base;
    // N3096 §§6.7.6.3/7, 6.7.8. A function typedef already
    // supplies the prototype. Preserve a written pointer's qualifiers
    // and reject array/function derivations before adjustment.
    if (ast::is_function(in_, type)) {
      if (context_ != PrototypeContext::direct_declaration || specifiers.qualifiers() != ast::Cv::none ||
          !supported_scalar_prototype(in_, type))
        return failure(PrototypeProblem::unsupported_parameter_type, begin);
      if (kind() == Tk::star) {
        if (!pointer_declarator(in_, type, tokens_, pos_, RowPointers::bind, 1))
          return failure(PrototypeProblem::unsupported_parameter_declarator, token());
        if (restrict_qualifier(kind()))
          return failure(PrototypeProblem::restricted_callback_pointer, token());
      } else {
        type = ast::adjust_parameter(in_, type);
      }
      std::optional<u32> name;
      if (take(Tk::identifier)) name = token() - 1;
      if (kind() != Tk::comma && kind() != Tk::r_paren)
        return failure(PrototypeProblem::unsupported_parameter_declarator, token());
      return Result(std::in_place, type, begin, token(), name);
    }
    // Check the original alias before an array qualifier can migrate to its element.
    if (alias_site && builtin_va_list_ && in_.canonical(*specifiers.written_alias()) == *builtin_va_list_) {
      if (context_ != PrototypeContext::direct_declaration || begin != *alias_site)
        return failure(PrototypeProblem::unsupported_va_list_parameter, begin);
      if (specifiers.qualifiers() != ast::Cv::none)
        return failure(PrototypeProblem::unsupported_va_list_parameter, *alias_site + 1);
      std::optional<u32> name;
      if (take(Tk::identifier)) name = token() - 1;
      if (kind() != Tk::comma && kind() != Tk::r_paren)
        return failure(PrototypeProblem::unsupported_va_list_parameter, token());
      // N3096 §6.7.6.3/6. The AMD64 array becomes an element pointer.
      // The AAPCS64 record remains a value, independent of ABI transport.
      Result result(std::in_place, ast::adjust_parameter(in_, type), begin, token(), name);
      result->written_va_list = type;
      return result;
    }
    // N3096 §§6.7.6.1/1–2, 6.7.8/3, 6.9.1. Preserve the ordinary
    // typedef spelling, including under one direct enum pointer.
    std::optional<PrototypeTypedefUse> record_typedef, enum_typedef;
    const bool enumeration = in_.types.is<ast::TEnum>(in_.canonical(type));
    if (!enum_tag && !struct_tag && (enumeration || in_.types.is<ast::TClass>(in_.canonical(type)))) {
      if (!alias_site || !nominal_typedef_site_) return failure(PrototypeProblem::unsupported_parameter_type, begin);
      const auto declaration = (*nominal_typedef_site_)(*alias_site);
      if (!declaration) return failure(PrototypeProblem::unsupported_parameter_type, begin);
      if (context_ == PrototypeContext::callback)
        return failure(PrototypeProblem::unsupported_callback_signature, *alias_site);
      const PrototypeTypedefUse use{*alias_site, *declaration};
      if (enumeration) {
        if (context_ != PrototypeContext::direct_declaration)
          return failure(PrototypeProblem::unsupported_parameter_type, *alias_site);
        if (kind() == Tk::l_paren)
          return failure(PrototypeProblem::unsupported_parameter_declarator, token(), *declaration);
        enum_typedef = use;
      } else {
        record_typedef = use;
      }
    }
    // N3096 §§6.7.6.1, 6.7.6.3/11, 6.7.8/3. Direct declarations,
    // function typedefs and members can name an incomplete structure.
    // Inline grouped parameters retain their narrower grammar.
    const auto record = struct_tag ? struct_tag : record_typedef;
    const u32 record_pointer_limit = context_ == PrototypeContext::direct_declaration ? 2 : 1;
    const bool value = record && context_ != PrototypeContext::callback &&
                       (kind() == Tk::identifier || kind() == Tk::comma || kind() == Tk::r_paren);
    // N3096 §§6.7.6.1, 6.7.6.3. The tag or typedef denotes
    // the callback result. Keep its written site on the outer formal.
    if (record && context_ == PrototypeContext::direct_declaration && kind() == Tk::l_paren) {
      if (const auto group = grouped_function_pointer(tokens_, pos_)) {
        auto parameter = read_grouped_callback(begin, type, mode, *group);
        if (parameter) {
          parameter->struct_tag = struct_tag;
          parameter->record_typedef = record_typedef;
        }
        return parameter;
      }
    }
    // N3096 §§6.7.6.2–3. A direct declaration can adjust a
    // structure array once the row resolver checks completeness.
    const bool record_array = record && context_ == PrototypeContext::direct_declaration && resolve_rows_ &&
                              (kind() == Tk::l_square || (kind() == Tk::identifier && pos_ + 1 < tokens_.size() &&
                                                         tokens_[pos_ + 1].kind == Tk::l_square));
    if (record && !value && !record_array && kind() != Tk::star)
      return failure(PrototypeProblem::unsupported_parameter_declarator, token(), record->declaration_token);
    // N3096 §§6.7.6.1–3, 6.7.7. In (*p)[n] and (*)[n], bind
    // the same pointer layers around the completed row instead of
    // its element. The grouped pointer can carry an outer restrict.
    const auto declarator = token();
    std::optional<ast::QualType> grouped;
    // N3096 §§6.7.6.3/7, 6.7.7. An abstract function suffix can
    // start here. Reserve (* for grouped callbacks and row pointers.
    const bool suffix = context_ == PrototypeContext::direct_declaration &&
                        kind() == Tk::l_paren && pos_ + 1 < tokens_.size() && tokens_[pos_ + 1].kind != Tk::star;
    if (!suffix && resolve_rows_ && kind() == Tk::l_paren && !ast::is_pointer(in_, type) &&
        !grouped_function_pointer(tokens_, pos_)) {
      ++pos_;
      if (kind() != Tk::star) return failure(PrototypeProblem::unsupported_parameter_declarator, declarator);
      grouped = type;
    }
    std::vector<u32> restrict_tokens;
    const auto limit = enum_typedef ? 1u : (record ? record_pointer_limit : max_pointer_depth);
    if (!pointer_declarator(in_, grouped ? *grouped : type, tokens_, pos_, RowPointers::bind, limit, &restrict_tokens)) {
      if (enum_typedef)
        return failure(PrototypeProblem::unsupported_parameter_declarator, token(), enum_typedef->declaration_token);
      if (!restrict_tokens.empty())
        return failure(PrototypeProblem::unsupported_parameter_restrict, first_token_ + restrict_tokens.front());
      return failure(PrototypeProblem::unsupported_parameter_declarator, grouped ? declarator : token(),
                     record.transform([](auto tag) { return tag.declaration_token; }));
    }
    for (auto& site : restrict_tokens) site += first_token_;
    if (!grouped && !record && !enum_typedef && kind() == Tk::l_paren && context_ == PrototypeContext::direct_declaration) {
      if (const auto group = grouped_function_pointer(tokens_, pos_)) {
        if (!restrict_tokens.empty())
          return failure(PrototypeProblem::unsupported_parameter_restrict, restrict_tokens.front());
        return read_grouped_callback(begin, type, mode, *group);
      }
    }
    if (context_ == PrototypeContext::callback) {
      // Reject array typedefs before adjustment erases the outer bound.
      auto leaf = type;
      while (ast::is_pointer(in_, leaf)) leaf = ast::pointee_of(in_, leaf);
      if (ast::is_array(in_, leaf) || in_.types.is<ast::TClass>(in_.canonical(leaf)))
        return failure(PrototypeProblem::unsupported_callback_signature, begin);
    }
    std::optional<u32> name;
    if (take(Tk::identifier)) name = token() - 1;
    if (grouped && (!take(Tk::r_paren) || kind() != Tk::l_square))
      return failure(PrototypeProblem::unsupported_parameter_declarator, declarator);
    // In T *restrict p[N] the qualifier belongs to the element,
    // not the outer pointer introduced by parameter adjustment.
    if (!grouped && !restrict_tokens.empty() && kind() == Tk::l_square)
      return failure(PrototypeProblem::unsupported_parameter_restrict, restrict_tokens.front());
    if (enum_tag && (kind() == Tk::l_square || kind() == Tk::l_paren))
      return failure(PrototypeProblem::unsupported_parameter_declarator, token());
    if (enum_typedef && (kind() == Tk::l_square || kind() == Tk::l_paren))
      return failure(PrototypeProblem::unsupported_parameter_declarator, ast::is_pointer(in_, type) ? declarator : token(),
                     enum_typedef->declaration_token);
    if (record && ((!record_array && kind() == Tk::l_square) || kind() == Tk::l_paren))
      return failure(PrototypeProblem::unsupported_parameter_declarator, token(), record->declaration_token);
    if (kind() == Tk::l_paren && context_ == PrototypeContext::direct_declaration) {
      if (!restrict_tokens.empty())
        return failure(PrototypeProblem::unsupported_parameter_restrict, restrict_tokens.front());
      return read_callback(begin, type, mode, name, pos_);
    }
    if (kind() == Tk::l_square) {
      if (context_ == PrototypeContext::callback)
        return failure(PrototypeProblem::unsupported_parameter_declarator, token());
      if (ast::is_array(in_, **base) && ast::is_pointer(in_, type))
        return failure(PrototypeProblem::unsupported_parameter_declarator, token());
      const auto element = ast::builtin_of(in_, type);
      if (!element && !record_array && !(resolve_rows_ && ast::is_array(in_, type)) &&
          (!ast::is_pointer(in_, type) || pointer_depth(in_, type) >= max_pointer_depth))
        return failure(PrototypeProblem::unsupported_parameter_declarator, token());
      if (element == ast::Builtin::void_) return failure(PrototypeProblem::invalid_array_element_type, token());
      ast::Cv qualifiers = ast::Cv::none;
      std::optional<ParameterArray> outer;
      if (!grouped) {
        const auto array = read_array(qualifiers);
        if (!array) return std::expected<ParameterDeclaration, DirectPrototypeError>(std::unexpect, array.error());
        outer = *array;
      }
      if (resolve_rows_) {
        // N3096 §§6.7.6.2–3. Only the outermost brackets may be
        // qualified or omitted. Keep each expression's source range.
        std::vector<ParameterArray> dimensions;
        if (outer) dimensions.push_back(*outer);
        while (kind() == Tk::l_square) {
          if (dimensions.size() == max_fixed_array_rank)
            return failure(PrototypeProblem::unsupported_parameter_declarator, token());
          const auto open = token();
          ++pos_;
          const auto start = token();
          if (kind() == Tk::kw_const || kind() == Tk::kw_volatile || kind() == Tk::kw_static ||
              restrict_qualifier(kind()))
            return failure(PrototypeProblem::unsupported_parameter_declarator, start);
          if (kind() == Tk::r_square || kind() == Tk::star)
            return failure(PrototypeProblem::unsupported_array_bound, start);
          if (!scan_array_bound(tokens_, pos_) || !take(Tk::r_square))
            return failure(PrototypeProblem::expected_array_close_bracket, token());
          dimensions.push_back({open, token() - 1, start, std::nullopt});
        }
        const auto form = grouped ? ParameterRowForm::complete : ParameterRowForm::adjusted;
        const auto row = (*resolve_rows_)(type, dimensions, earlier, form);
        if (!row) return std::expected<ParameterDeclaration, DirectPrototypeError>(std::unexpect, row.error());
        if (grouped)
          return Result(std::in_place, bind_row_pointer(in_, *grouped, *row), begin, token(), name,
                        std::nullopt, std::nullopt, std::move(restrict_tokens));
        type = *row;
      }
      // Only the outer bound disappears in parameter adjustment.
      const auto unbounded = in_.intern_type(ast::TArray{type, ast::ConstId::none});
      auto adjusted = ast::adjust_parameter(in_, unbounded);
      // Adjustment uses the canonical array. Keep the written element
      // alias on the parameter object just as for a pointer declarator.
      if (in_.canonical(type) != type) adjusted = ast::pointer_to(in_, type);
      return Result(std::in_place, ast::with_cv(adjusted, qualifiers), begin, token(), name, outer,
                    struct_tag, std::move(restrict_tokens), record_typedef);
    }
    // A pointer alias can supply the inner star. Preserve its own
    // declaration anchor without requiring another written star.
    if (alias_site && !record_typedef && !enum_typedef && context_ == PrototypeContext::direct_declaration &&
        nominal_typedef_site_ && ast::is_pointer(in_, type)) {
      if (const auto prior = (*nominal_typedef_site_)(*alias_site))
        record_typedef = PrototypeTypedefUse{*alias_site, *prior};
    }
    // N3096 §§6.7.3, 6.7.6.3/6. A typedef can supply the array
    // without written brackets. Canonical adjustment keeps element cv.
    if (ast::is_array(in_, type)) type = ast::adjust_parameter(in_, type);
    return Result(std::in_place, type, begin, token(), name, std::nullopt, struct_tag,
                  std::move(restrict_tokens), record_typedef, std::nullopt,
                  std::vector<ParameterDeclaration>{}, enum_typedef);
  }

  ast::Interners& in_;
  std::span<const Tok> tokens_;
  u32 first_token_;
  std::optional<LookupPrototypeTypedef> lookup_typedef_;
  std::optional<ResolveParameterRows> resolve_rows_;
  std::optional<LookupPrototypeStruct> lookup_struct_;
  PrototypeContext context_;
  std::optional<NominalTypedefSite> nominal_typedef_site_;
  std::optional<ast::QualType> builtin_va_list_;
  std::unordered_map<u32, ParameterBinding> names_;
  u32 pos_ = 0;
};

}  // namespace

std::optional<GroupedFunctionPointer> grouped_function_pointer(std::span<const lex::Tok> tokens, ast::u32 pos,
                                                               bool allow_table) {
  const auto kind = [&](u32 at) { return at < tokens.size() ? tokens[at].kind : Tk::eof; };
  if (kind(pos) != Tk::l_paren || kind(pos + 1) != Tk::star) return std::nullopt;
  pos += 2;
  BuiltinSpecifiers qualifiers;
  std::optional<u32> restricted;
  for (;; ++pos) {
    const auto key = kind(pos);
    if (key == Tk::kw_const || key == Tk::kw_volatile) qualifiers.add(key, pos);
    else if (restrict_qualifier(key)) restricted = restricted.value_or(pos);
    else break;
  }
  std::optional<u32> name;
  if (kind(pos) == Tk::identifier) name = pos++;
  // N3096 §§6.7.6.1–3. In (*p[n])(T) the bound belongs to p.
  // Only object declarations opt in. Their normal bound parser checks
  // the expression and storage limits after we identify the prototype.
  if (allow_table && name && kind(pos) == Tk::l_square) {
    ++pos;
    if (!scan_array_bound(tokens, pos)) return std::nullopt;
    ++pos;
  }
  if (kind(pos) != Tk::r_paren || kind(pos + 1) != Tk::l_paren) return std::nullopt;
  return GroupedFunctionPointer{pos + 1, name, restricted, qualifiers.qualifiers()};
}

std::expected<DirectPrototype, DirectPrototypeError> parse_direct_prototype(
    ast::Interners& in, ast::QualType return_type, ast::Compatibility compatibility,
    std::span<const Tok> tokens, u32 first_token, std::optional<LookupPrototypeTypedef> lookup_typedef,
    std::optional<ResolveParameterRows> resolve_rows, std::optional<LookupPrototypeStruct> lookup_struct,
    PrototypeForm form, std::optional<NominalTypedefSite> nominal_typedef_site,
    std::optional<ast::QualType> builtin_va_list) {
  const auto context = form == PrototypeForm::ordinary ? PrototypeContext::ordinary : PrototypeContext::direct_declaration;
  return PrototypeParser(in, tokens, first_token, lookup_typedef, resolve_rows, lookup_struct, context,
                         nominal_typedef_site, builtin_va_list)
      .parse(return_type, compatibility, form == PrototypeForm::returning_callback);
}

}  // namespace ycxx::c23
