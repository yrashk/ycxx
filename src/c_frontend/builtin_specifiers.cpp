module ycxx.c23.builtin_specifiers;

import std;
import ycxx.ast;
import ycxx.lex;
import ycxx.sema.builtin_specifiers;

namespace ycxx::c23 {

using lex::Tk;

bool BuiltinSpecifiers::add(Tk kind, ast::u32 token) {
  if (kind == Tk::kw_const || kind == Tk::kw_volatile) {
    // Repeated qualifiers are permitted (N3096 §6.7.3/6, N3220 §6.7.4.1/6).
    const auto qualifier = kind == Tk::kw_const ? ast::Cv::const_ : ast::Cv::volatile_;
    qualifiers_ = ast::Cv(std::to_underlying(qualifiers_) | std::to_underlying(qualifier));
    return true;
  }

  if (!specifiers_.add(kind)) return false;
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
  if (specifiers_.size() == 0) return std::nullopt;
  return ast::builtin(in, *sema::classify_builtin(specifiers_), qualifiers_);
}

}  // namespace ycxx::c23
