// [class.member.lookup]: identical designated types merge across base subobjects.
// XFAIL: gcc GCC 16.2 diagnoses distinct inherited aliases for the same type as ambiguous.
struct Left { using T = short; };
struct Right { typedef signed short int T; };
struct Combined : Left, Right {
  using Published = T;
  int member() { return sizeof(T); }
};
static_assert(sizeof(Combined::Published) == sizeof(short));

namespace N {
template <class T>
struct B {
  T v{};
};
}  // namespace N
struct RightB : N::B<int> {};
struct LeftB {
  using B = N::B<int>;
};
struct Combined2 : RightB, LeftB {
  using Published = B;
  B member() { return B{1}; }
};
static_assert(__is_same(Combined2::Published, N::B<int>));
