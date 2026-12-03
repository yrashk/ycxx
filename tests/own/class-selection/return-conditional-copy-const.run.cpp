// #1876 [expr.cond]/4.3.1, [stmt.return]/2, [class.copy.ctor]/1
// A const class lvalue and a class prvalue: the lvalue is copied into a `const T` prvalue.
template <class A, class B>
constexpr bool same = false;
template <class A>
constexpr bool same<A, A> = true;

int copies;

struct Counted {
  int payload;
  explicit Counted(int value) noexcept : payload(value) {}
  Counted() noexcept : payload(-1) {}
  Counted(const Counted& other) noexcept : payload(other.payload) { ++copies; }
};

const Counted make_const(int v) noexcept { return Counted{v}; }

bool flag;
const Counted kept{5};
Counted plain{6};
static_assert(same<decltype(flag ? kept : Counted{1}), const Counted>);
static_assert(same<decltype(flag ? Counted{1} : kept), const Counted>);
static_assert(same<decltype(flag ? plain : make_const(1)), const Counted>);
static_assert(same<decltype(flag ? kept : make_const(1)), const Counted>);

// cmath_fp.hpp's __wide_shr: a const reference parameter or a call.
template <int N>
Counted shifted(const Counted& x, int s) noexcept {
  return s == 0 ? x : Counted{x.payload + s * N};
}

// format_base.hpp's basic_format_args::get: an element through a pointer to const, or a default.
struct Args {
  int size;
  const Counted* data;
  Counted get(int i) const noexcept { return i < size ? data[i] : Counted(); }
};

Counted either(bool b, const Counted& c) noexcept { return b ? make_const(7) : c; }

int main() {
  Counted a = shifted<10>(kept, 0);
  if (a.payload != 5 || copies != 1) return 1;
  Counted b = shifted<10>(kept, 2);
  if (b.payload != 25 || copies != 1) return 2;
  const Counted arr[] = {Counted{3}, Counted{4}};
  Args args{2, arr};
  Counted c = args.get(1);
  if (c.payload != 4 || copies != 2) return 3;
  Counted d = args.get(2);
  if (d.payload != -1 || copies != 2) return 4;
  Counted e = either(false, plain);
  if (e.payload != 6 || copies != 3) return 5;
  Counted f = either(true, plain);
  if (f.payload != 7 || copies != 3) return 6;
  Counted g = flag ? kept : Counted{8};
  if (g.payload != 8 || copies != 3) return 7;
  return 0;
}
