// [dcl.spec.auto.general]/3, [dcl.type.auto.deduct]: a constrained placeholder as a function's
// leading return type, on free functions, members, member templates and members of class
// templates, declared and defined apart or together, and with a qualified concept name.
template<class T> concept Integer = __is_same(T, int);
namespace N { template<class T> concept Integral = __is_same(T, int); }

Integer auto free_fn() { return 1; }
N::Integral auto qualified_fn() { return 2; }
::N::Integral auto global_fn() { return 3; }

struct Owner {
  template<class T> Integer auto get(T value) const noexcept { return value; }
  Integer auto join() const noexcept;
  Integer auto inline_member() { return 4; }
  static Integer auto static_member() { return 5; }
};
inline Integer auto Owner::join() const noexcept { return 42; }

template<class T> struct Box {
  Integer auto size() const { return 6; }
  Integer auto later();
};
template<class T> Integer auto Box<T>::later() { return 7; }

template<class T> Integer auto from(T) { return 8; }

int main() {
  Owner o;
  int sum = free_fn() + qualified_fn() + global_fn() + o.get(9) + o.join() + o.inline_member() +
            Owner::static_member() + Box<char>{}.size() + Box<char>{}.later() + from(1.0);
  return sum == 1 + 2 + 3 + 9 + 42 + 4 + 5 + 6 + 7 + 8 ? 0 : 1;
}
