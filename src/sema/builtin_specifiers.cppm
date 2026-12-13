// Standard builtin type combinations common to C and C++.
export module ycxx.sema.builtin_specifiers;

import std;
import ycxx.ast;
import ycxx.lex;

export namespace ycxx::sema {

enum class BuiltinSpecifierProblem { repeated, incompatible };

struct BuiltinSpecifierCounts {
  unsigned void_ = 0, bool_ = 0, char_ = 0, short_ = 0, int_ = 0, long_ = 0;
  unsigned signed_ = 0, unsigned_ = 0, float_ = 0, double_ = 0;

  // Count a recognized specifier. Qualifiers and language-specific types stay with the caller.
  bool add(lex::Tk kind);
  unsigned sign() const { return signed_ + unsigned_; }
  unsigned size() const { return void_ + bool_ + char_ + short_ + int_ + long_ + sign() + float_ + double_; }
};

// Classify a nonempty multiset independently of its source order.
std::expected<ast::Builtin, BuiltinSpecifierProblem> classify_builtin(const BuiltinSpecifierCounts& s);

}  // namespace ycxx::sema
