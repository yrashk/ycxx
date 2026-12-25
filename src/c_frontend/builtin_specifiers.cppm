// C23 standard real scalar and void type specifiers. The declaration parser supplies the
// tokens it encounters, including those interleaved with other declaration specifiers.
export module ycxx.c23.builtin_specifiers;

import std;
import ycxx.ast;
import ycxx.lex;
import ycxx.sema.builtin_specifiers;

export namespace ycxx::c23 {

using sema::BuiltinSpecifierProblem;
using LookupTypedef = std::function_ref<std::optional<ast::QualType>(ast::u32)>;

struct BuiltinSpecifierError {
  ast::u32 token;
  BuiltinSpecifierProblem problem;
};

class BuiltinSpecifiers {
public:
  // A false return leaves the token for another declaration production. A recognized
  // invalid specifier is consumed, with its region token index retained for diagnostics.
  bool add(lex::Tk kind, ast::u32 token, std::optional<LookupTypedef> lookup = std::nullopt);
  ast::Cv qualifiers() const { return qualifiers_; }
  std::optional<ast::QualType> written_alias() const { return alias_; }

  // No type is present if only qualifiers or other declaration specifiers were seen.
  // The enclosing declaration decides whether inference permits this.
  std::expected<std::optional<ast::QualType>, BuiltinSpecifierError> resolve(ast::Interners& in) const;

private:
  sema::BuiltinSpecifierCounts specifiers_;
  std::optional<ast::QualType> alias_;
  ast::Cv qualifiers_ = ast::Cv::none;
  std::optional<BuiltinSpecifierError> error_;
};

// N3096 §§5.2.4.1, 6.7.6/7. Count typedef-derived layers as well as
// written stars. Leave the first unsupported star for the caller's diagnostic.
inline constexpr ast::u32 max_pointer_depth = 128;
inline constexpr ast::u32 max_fixed_array_rank = 32;
ast::u32 pointer_depth(const ast::Interners& in, ast::QualType type);
// Only callers that bind array suffixes inside grouped pointer layers
// can admit (*p)[n] or a pointer to an array typedef.
enum class RowPointers { reject, bind };
bool restrict_qualifier(lex::Tk kind);
// Only a direct parameter may collect written outer restrict qualifiers.
// Report their indices relative to tokens, independently of pointer CV.
bool pointer_declarator(ast::Interners& in, ast::QualType& type,
                        std::span<const lex::Tok> tokens, ast::u32& pos,
                        RowPointers rows = RowPointers::reject, ast::u32 depth_limit = max_pointer_depth,
                        std::vector<ast::u32>* outer_restrict = nullptr);

// Apply the grouped stars to a checked fixed row in both named and
// abstract declarators. The row replaces the original non-pointer base.
ast::QualType bind_row_pointer(ast::Interners& in, ast::QualType pointer, ast::QualType row);

// Read an identifier or transparent group after any outer pointer
// prefix. Return the identifier site, leaving pos on the last token
// of the direct declarator (before any suffix).
std::optional<ast::u32> object_name(ast::Interners& in, ast::QualType& type,
                                     std::span<const lex::Tok> tokens, ast::u32& pos);

// Stop on the matching ] or the first enclosing declaration boundary.
bool scan_array_bound(std::span<const lex::Tok> tokens, ast::u32& pos);

}  // namespace ycxx::c23
