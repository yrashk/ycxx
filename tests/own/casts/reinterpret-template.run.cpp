// CHECKS: length-3 length-2 b-0 static-cast-b word-0xffffffffu widened word-5u back r-value tag
// CHECKS: h-tag
#include "../coverage-checks.h"
// #199, [expr.reinterpret.cast], [temp.res]: casts in function templates, with dependent and
// non-dependent operands and targets, check the values each instantiation produces.
// The byte views assume a little-endian target, which every ycxx target is.
// EXIT: 0
template <class T> unsigned long length(const T* s) {
  return __builtin_strlen(reinterpret_cast<const char*>(s));
}

template <class T> const unsigned char* bytes(const T* p) {
  return reinterpret_cast<const unsigned char*>(p);
}

template <class T> T& view(unsigned& u) { return reinterpret_cast<T&>(u); }

// A non-dependent operand and target inside a template.
template <class T> T widened(signed char& c) { return T(reinterpret_cast<char&>(c)); }

template <class T> unsigned long bits(T* p) { return reinterpret_cast<unsigned long>(p); }
template <class T> T* restored(unsigned long b) { return reinterpret_cast<T*>(b); }

template <class T> T&& moved(T& x) { return reinterpret_cast<T&&>(x); }

struct Header { unsigned tag; unsigned size; };
template <class T> T* first_member(Header& h) { return reinterpret_cast<T*>(&h); }

using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
  checks.fail_if("length-3", (length("abc") != 3) ? true : false);
  const unsigned char text[] = {'h', 'i', 0};
  checks.fail_if("length-2", (length(text) != 2) ? true : false);

  unsigned word = 0x04030201u;
  const unsigned char* b = bytes(&word);
  checks.fail_if("b-0", (b[0] != 1 || b[1] != 2 || b[3] != 4) ? true : false);
  checks.fail_if("static-cast-b", (static_cast<const void*>(b) != &word) ? true : false);

  int& signed_view = view<int>(word);
  signed_view = -1;
  checks.fail_if("word-0xffffffffu", (word != 0xffffffffu) ? true : false);

  signed char c = 'x';
  checks.fail_if("widened", (widened<int>(c) != 'x') ? true : false);
  view<int>(word) = 5;
  checks.fail_if("word-5u", (word != 5u) ? true : false);

  int items[2] = {11, 22};
  unsigned long address = bits(items + 1);
  int* back = restored<int>(address);
  checks.fail_if("back", (back != items + 1 || *back != 22) ? true : false);

  int value = 9;
  int&& r = moved(value);
  checks.fail_if("r-value", (&r != &value) ? true : false);

  Header h{7, 8};
  unsigned* tag = first_member<unsigned>(h);
  if (checks.fail_if("tag", (tag != &h.tag || *tag != 7) ? true : false))
    return 10;
  *tag = 70;
  checks.fail_if("h-tag", (h.tag != 70) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
