// [temp.explicit], [temp.inst]. A layout query can instantiate a declaration
// before Later is complete. The explicit definition demands its initializer later.
// XFAIL: ycxx explicit static data member instantiation is unsupported (#315).
using size_type = decltype(sizeof(char));
namespace layout {
  template<size_type N> constexpr size_type value = N;
}
template<class T> struct Shape {
  static constexpr size_type alignment = layout::value<alignof(T)>;
};

struct Later;
static_assert(sizeof(Shape<Later>) > 0);
struct Later { long value; };
template const size_type Shape<Later>::alignment;
static_assert(Shape<Later>::alignment == alignof(Later));
