// [temp.spec.partial.member], [temp.mem]: an in-class partial specialization of a member class
// template, matched through a dependent alias, with the enclosing class's arguments bound.
template<class... Ts> struct product {};
template<class Tag>
struct impls {
  template<class D> struct sig;
  template<class... Ts> struct sig<product<Ts...>> {
    static int count() { return sizeof...(Ts) + Tag::bias; }
  };
  template<class S> using csigs = sig<S>;
  template<class S> static int get() { return csigs<S>::count(); }
};
struct tag { static constexpr int bias = 40; };
int main() { return impls<tag>::get<product<int, char>>() == 42 ? 0 : 1; }
