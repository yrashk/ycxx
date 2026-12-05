// [dcl.align], [class.pre]: `struct alignas(...) Name {` at namespace scope, as a member, and as
// a member of a class template, each followed by every kind of declaration that can come next,
// so the item splitter keeps each one whole (#303; AGENTS.md).
namespace ns {
struct alignas(8) A1 { char c; };
struct alignas(8) A2 { char c; } a2, *pa2;
enum E1 { e1 };
struct alignas(8) A3 { char c; };
constexpr int v1 = sizeof(A3);
struct alignas(8) A4 { char c; };
int f1();
struct alignas(8) A5 { char c; };
constexpr int f2() { return alignof(A5); }
struct alignas(8) A6 { char c; };
using U1 = A6;
struct alignas(8) A7 { char c; };
static_assert(alignof(A7) == 8);
struct alignas(8) A8 { char c; };
template <class T> struct T1 { T t; };
struct alignas(8) [[maybe_unused]] A9 { char c; };
typedef int I1;
struct [[maybe_unused]] alignas(8) A10 { char c; };
namespace inner {}
}  // namespace ns
static_assert(alignof(ns::A1) == 8 && alignof(ns::A2) == 8 && alignof(ns::A9) == 8 && alignof(ns::A10) == 8);
static_assert(ns::v1 == 8 && ns::f2() == 8);

struct Plain {
  struct alignas(8) M1 { char c; };
  struct alignas(8) M2 { char c; } m2;
  int f() const { return sizeof(M1); }
  struct alignas(8) M3 { char c; };
  int g() const;
  struct alignas(8) M4 { char c; };
  static int s;
  struct alignas(8) M5 { char c; };
  enum E { e };
  struct alignas(8) M6 { char c; };
  using U = M6;
  struct alignas(8) M7 { char c; };
  static_assert(sizeof(M7) == 8);
  struct alignas(8) M8 { char c; };
  template <class T> int h(T) const { return 1; }
  struct alignas(8) M9 { char c; };
 public:
  struct alignas(8) M10 { char c; };
  Plain() = default;
  struct alignas(8) M11 { char c; };
  friend int peek(const Plain&) { return 0; }
  struct alignas(8) M12 { char c; };
  struct Nested { int i; };
  struct alignas(8) M13 { char c; };
  int field;
  struct alignas(8) M14 { char c; };
};
static_assert(alignof(Plain::M1) == 8 && alignof(Plain::M14) == 8 && sizeof(Plain::M2) == 8);
static_assert(__builtin_offsetof(Plain, field) == 8 && sizeof(Plain) == 16);

template <class T> struct Templ {
  struct alignas(T) M1 { char c; };
  struct alignas(T) M2 { char c; } m2;
  int f() const { return sizeof(M1); }
  struct alignas(T) M3 { char c; };
  int g() const;
  struct alignas(T) M4 { char c; };
  static int s;
  struct alignas(T) M5 { char c; };
  enum E { e };
  struct alignas(T) M6 { char c; };
  using U = M6;
  struct alignas(T) M7 { char c; };
  static_assert(sizeof(M7) == sizeof(T));
  struct alignas(T) M8 { char c; };
  template <class V> int h(V) const { return 1; }
  struct alignas(T) M9 { char c; };
 public:
  struct alignas(T) M10 { char c; };
  Templ() = default;
  struct alignas(T) M11 { char c; };
  struct alignas(T) M12 { char c; };
  struct Nested { int i; };
  struct alignas(T) M13 { char c; };
  T field;
  struct alignas(T) M14 { char c; };
};
static_assert(alignof(Templ<long>::M1) == 8 && alignof(Templ<long>::M14) == 8 && sizeof(Templ<long>::M2) == 8);
static_assert(alignof(Templ<int>::U) == 4 && sizeof(Templ<long>) == 16);
int use() { return Templ<long>().f() + Templ<int>().f() + Plain().f(); }
