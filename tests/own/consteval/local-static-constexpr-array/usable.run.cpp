// CHECKS: static-and-automatic-literals lambda-initializers template-specialization
#include "../../coverage-checks.h"
// [expr.const], [dcl.constexpr], [dcl.init.string]: a block-scope static constexpr array is usable
// in constant expressions: read directly, from a lambda in a later initializer, and passed by
// pointer, whether it is initialized by a braced list or a string literal (#1901).
// EXIT: 0
constexpr int length(const char* p) {
  int n = 0;
  while (p[n] != '\0') ++n;
  return n;
}

int literal() {
  static constexpr char src[] = "0123";
  static_assert(src[1] == 0x31 && sizeof(src) == 5);
  constexpr int n = src[2];
  return n;
}
int automatic_literal() {
  constexpr char src[] = "0123";
  static_assert(src[1] == 0x31 && length(src) == 4);
  return src[0];
}
int braced_from_lambda() {
  static constexpr int src[] = {1, 2};
  static constexpr int n = [] { return src[1]; }();
  return n;
}
int literal_from_lambda() {
  static constexpr char src[] = "0123";
  constexpr int n = [] { return length(src) + src[3]; }();
  return n;
}

// libycxx's num_get::accumulate (locale_num.hpp): a table built from a static constexpr string by
// a lambda in a later static constexpr initializer, in a member function of a class template.
template <class C> struct Get {
  static int accumulate(unsigned char x) {
    static constexpr char src[] = "0123456789abcdefpxABCDEFPX+-";
    static constexpr auto atom_of = [] {
      struct table {
        char c[256] = {};
        constexpr char operator[](unsigned char i) const { return c[i]; }
      } t;
      for (const char* p = src; *p != '\0'; ++p) t.c[static_cast<unsigned char>(*p)] = *p;
      return t;
    }();
    C atoms[sizeof(src)];
    for (unsigned i = 0; i != sizeof(src); ++i) atoms[i] = static_cast<C>(src[i]);
    return atom_of[x] + (atoms[1] - '0');
  }
};

using Coverage = ycxx_test::Checks<3>;

int exercise(Coverage& checks) {
  checks.check("static-and-automatic-literals", !(literal() != 0x32 || automatic_literal() != 0x30));
  checks.check("lambda-initializers", !(braced_from_lambda() != 2 || literal_from_lambda() != 4 + 0x33));
  checks.check("template-specialization", !(Get<char>::accumulate('7') != '7' + 1 || Get<char>::accumulate('z') != 1));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
