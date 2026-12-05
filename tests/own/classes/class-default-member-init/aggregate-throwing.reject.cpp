// YCXX-only coverage gate: aggregate initialization that omits a member whose class-type default
// may throw needs cleanup of the earlier elements, which aggregate initialization lacks (#2160).
// Default-initialization uses the implicit default constructor, which unwinds (#118).
// XFAIL: clang Clang destroys the completed elements when the default throws.
// XFAIL: gcc GCC destroys the completed elements when the default throws.
struct Sum {
  int total = 0;
  Sum(int a, int b) : total(a + b) {}
};
struct P { int a; Sum s{4, 5}; };

int defaulted() { P p; return p.s.total; }
int omitted() { P p{1}; return p.s.total; } //! error
