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

ast::u32 pointer_depth(const ast::Interners& in, ast::QualType type) {
  ast::u32 count = 0;
  while (ast::is_pointer(in, type)) {
    ++count;
    type = ast::pointee_of(in, type);
  }
  return count;
}

bool restrict_qualifier(Tk kind) {
  return kind == Tk::kw_restrict || kind == Tk::kw___restrict || kind == Tk::kw___restrict__;
}

bool pointer_declarator(ast::Interners& in, ast::QualType& type,
                        std::span<const lex::Tok> tokens, ast::u32& pos,
                        RowPointers rows, ast::u32 depth_limit, std::vector<ast::u32>* outer_restrict) {
  if (pos >= tokens.size() || tokens[pos].kind != Tk::star) return true;
  if (rows == RowPointers::reject && ast::is_array(in, type)) return false;
  auto depth = pointer_depth(in, type);
  do {
    if (depth >= std::min(depth_limit, max_pointer_depth)) return false;
    ++depth;
    ++pos;
    // N3096 §6.7.6.1/1–2, N3220 §6.7.7.2/1–2. Preserve the written
    // pointee (including any typedef) and qualify only the new pointer.
    type = ast::pointer_to(in, type);
    while (pos < tokens.size()) {
      const auto kind = tokens[pos].kind;
      if (kind == Tk::kw_const || kind == Tk::kw_volatile)
        type = ast::with_cv(type, kind == Tk::kw_const ? ast::Cv::const_ : ast::Cv::volatile_);
      else if (outer_restrict && restrict_qualifier(kind))
        outer_restrict->push_back(pos);
      else
        break;
      ++pos;
    }
    // N3096 §§6.7.3/2, 6.7.6.3/14. Do not discard inner qualification
    // or allow restrict to qualify a pointer to a function.
    if (outer_restrict && !outer_restrict->empty() &&
        ((pos < tokens.size() && tokens[pos].kind == Tk::star) || ast::is_function(in, ast::pointee_of(in, type))))
      return false;
  } while (pos < tokens.size() && tokens[pos].kind == Tk::star);
  return true;
}

ast::QualType bind_row_pointer(ast::Interners& in, ast::QualType pointer, ast::QualType row) {
  std::vector<ast::Cv> layers;
  while (ast::is_pointer(in, pointer)) {
    layers.push_back(ast::cv_of(pointer));
    pointer = ast::pointee_of(in, pointer);
  }
  for (auto cv : layers | std::views::reverse) row = ast::with_cv(ast::pointer_to(in, row), cv);
  return row;
}

std::optional<ast::u32> object_name(ast::Interners& in, ast::QualType& type,
                                     std::span<const lex::Tok> tokens, ast::u32& pos) {
  // N3096 §6.7.6/6. Parentheses around an identifier or a pointer
  // declarator do not create a type. Consume them without recursion.
  const auto kind = [&](ast::u32 at) { return at < tokens.size() ? tokens[at].kind : Tk::eof; };
  if (kind(pos) == Tk::identifier) return pos;
  auto next = pos;
  ast::u32 groups = 0;
  while (kind(next) == Tk::l_paren) {
    ++groups;
    ++next;
    if (!pointer_declarator(in, type, tokens, next, RowPointers::bind)) return std::nullopt;
  }
  if (kind(next) != Tk::identifier) return std::nullopt;
  const auto name = next++;
  for (; groups; --groups)
    if (kind(next++) != Tk::r_paren) return std::nullopt;
  // Callers bind an array suffix around or inside the grouped stars.
  // Never flatten (*f)() into a function.
  if (kind(next) == Tk::l_paren) return std::nullopt;
  pos = next - 1;
  return name;
}

bool scan_array_bound(std::span<const lex::Tok> tokens, ast::u32& pos) {
  ast::u32 brackets = 0, parens = 0;
  for (; pos < tokens.size(); ++pos) {
    const auto kind = tokens[pos].kind;
    if (kind == Tk::r_square && !brackets) return true;
    if (kind == Tk::eof || kind == Tk::semi || kind == Tk::l_brace || kind == Tk::r_brace ||
        (kind == Tk::r_paren && !parens)) return false;
    if (kind == Tk::l_square) ++brackets;
    if (kind == Tk::r_square) --brackets;
    if (kind == Tk::l_paren) ++parens;
    if (kind == Tk::r_paren) --parens;
  }
  return false;
}

}  // namespace ycxx::c23
