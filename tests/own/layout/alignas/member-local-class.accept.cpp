// [dcl.align], [class.nest], [class.local]: alignment-specifiers on the class-head of a member
// class of an ordinary class, and of a local class, including one in a function template (#303).
struct Outer {
  struct alignas(8) Member { char c; };
  struct alignas(4) alignas(16) Wide { int i; };
  char lead;
  Member member;
  Wide wide;
};
static_assert(alignof(Outer::Member) == 8 && sizeof(Outer::Member) == 8);
static_assert(alignof(Outer::Wide) == 16 && sizeof(Outer::Wide) == 16);
static_assert(__builtin_offsetof(Outer, member) == 8 && __builtin_offsetof(Outer, wide) == 16);
static_assert(sizeof(Outer) == 32 && alignof(Outer) == 16);

struct Holder {
  struct alignas(double) Typed { char c; } typed;  // declarators after the definition
  char tail;
};
static_assert(sizeof(Holder) == 16 && __builtin_offsetof(Holder, tail) == 8);

constexpr unsigned long local_size() {
  struct alignas(16) Local { char c; };
  Local values[2]{};
  return sizeof values + alignof(Local);
}
static_assert(local_size() == 48);

template <class T> constexpr unsigned long templated_local() {
  struct alignas(T) Local { char c; };
  return sizeof(Local) * 100 + alignof(Local);
}
static_assert(templated_local<int>() == 404);
static_assert(templated_local<double>() == 808);

int main() {
  struct alignas(8) Point { short x, y; };
  return sizeof(Point) == 8 && alignof(Point) == 8 ? 0 : 1;
}
