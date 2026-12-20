module ycxx.c23.builtin_specifiers;

import std;
import ycxx.ast;
import ycxx.lex;
import ycxx.sema.builtin_specifiers;

namespace ycxx::c23 {

using lex::Tk;

bool BuiltinSpecifiers::add(Tk kind, ast::u32 token, std::optional<LookupTypedef> lookup) {
  if (kind == Tk::kw_const || kind == Tk::kw_volatile) {
    // Repeated qualifiers are permitted (N3096 §6.7.3/6, N3220 §6.7.4.1/6).
    const auto qualifier = kind == Tk::kw_const ? ast::Cv::const_ : ast::Cv::volatile_;
    qualifiers_ = ast::Cv(std::to_underlying(qualifiers_) | std::to_underlying(qualifier));
    return true;
  }

  // A visible typedef can supply the type, even after qualifiers. Once a
  // type is present an identifier can instead name the declarator
  // (N3096 §§6.7.2/2, 6.7.6.3/10, N3220 §§6.7.3.1/2, 6.7.7.4/10).
  if (kind == Tk::identifier && lookup && !alias_ && specifiers_.size() == 0) {
    alias_ = (*lookup)(token);
    return alias_.has_value();
  }
  if (!specifiers_.add(kind)) return false;
  if (alias_ && !error_) error_ = BuiltinSpecifierError{token, BuiltinSpecifierProblem::incompatible};
  if (!error_) {
    // Every nonempty prefix of a valid ordinary multiset is itself valid.
    if (const auto type = sema::classify_builtin(specifiers_); !type)
      error_ = BuiltinSpecifierError{token, type.error()};
  }
  return true;
}

std::expected<std::optional<ast::QualType>, BuiltinSpecifierError> BuiltinSpecifiers::resolve(
    ast::Interners& in) const {
  if (error_) return std::unexpected(*error_);
  if (alias_) return in.qualified(*alias_, qualifiers_);
  if (specifiers_.size() == 0) return std::nullopt;
  return ast::builtin(in, *sema::classify_builtin(specifiers_), qualifiers_);
}

ast::QualType pointer_after_star(ast::Interners& in, ast::QualType pointee,
                                std::span<const lex::Tok> tokens, ast::u32& pos) {
  // N3096 §6.7.6.1/1–2, N3220 §6.7.7.2/1–2.
  auto pointer = ast::pointer_to(in, pointee);
  while (pos < tokens.size()) {
    const auto kind = tokens[pos].kind;
    if (kind != Tk::kw_const && kind != Tk::kw_volatile) break;
    pointer = ast::with_cv(pointer, kind == Tk::kw_const ? ast::Cv::const_ : ast::Cv::volatile_);
    ++pos;
  }
  return pointer;
}

ast::u32 pointer_depth(const ast::Interners& in, ast::QualType type) {
  ast::u32 count = 0;
  while (ast::is_pointer(in, type)) {
    ++count;
    type = ast::pointee_of(in, type);
  }
  return count;
}

bool pointer_declarator(ast::Interners& in, ast::QualType& type,
                        std::span<const lex::Tok> tokens, ast::u32& pos) {
  if (pos >= tokens.size() || tokens[pos].kind != Tk::star) return true;
  if (ast::is_array(in, type)) return false;
  auto depth = pointer_depth(in, type);
  do {
    if (depth >= max_pointer_depth) return false;
    ++depth;
    ++pos;
    type = pointer_after_star(in, type, tokens, pos);
  } while (pos < tokens.size() && tokens[pos].kind == Tk::star);
  return true;
}

}  // namespace ycxx::c23
