// A class named in its own base-clause is an incomplete class whose class-key is known
// ([basic.scope.pdecl]/7): __is_class and __is_union apply to it ([meta.unary.cat]). The CRTP
// bases of std::ranges::range_adaptor_closure and std::execution::sender_adaptor_closure
// constrain their argument this way.
template <class T> inline constexpr bool is_class_v = __is_class(T);
template <class T> inline constexpr bool is_union_v = __is_union(T);

template <class D>
  requires is_class_v<D> && (!is_union_v<D>)
struct Closure {
  static constexpr int tag = 1;
};

template <class D>
  requires __is_class(D)
struct DirectClosure {
  static constexpr int direct = 2;
};

struct Fn : Closure<Fn> {};
class Kept : public DirectClosure<Kept> {};

namespace detail {
struct Fn : Closure<Fn>, DirectClosure<Fn> {};
}

struct Outer {
  struct Member : Closure<Member> {};
  struct Declared;
};
struct Outer::Declared : DirectClosure<Outer::Declared> {};

template <class T>
struct Wrapper : Closure<Wrapper<T>> {};

int local() {
  struct Local : Closure<Local> {};
  return Local::tag;
}

int main() {
  int r = Fn::tag + Kept::direct + detail::Fn::tag + detail::Fn::direct + Outer::Member::tag +
          Outer::Declared::direct + Wrapper<int>::tag + local();
  return r == 1 + 2 + 1 + 2 + 1 + 2 + 1 + 1 ? 0 : 1;
}
