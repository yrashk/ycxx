// #2096: `class-key simple-template-id` names a class template's specialization
// ([dcl.type.elab]/1) at namespace scope, as a member and in a member class of a class template,
// each followed by what can come next (AGENTS.md: the item splitter). The splitter takes
// `struct X<args>` followed by a declarator as a declaration of that declarator, not of `X`.
template <class T> struct Box { T v{}; };
template <class T> union Cell { T v; };

struct Box<int>* p0 = nullptr;
struct Box<long> b0, *p1 = &b0;
union Cell<int>* c0;
struct Box<char> f0(struct Box<char> b) { return b; }
struct Box<short>& r0 = *new Box<short>;
const struct Box<int> k0{};
int after0 = 1;

struct M {
  struct Box<int>* p;
  struct Box<long> b, *q;
  friend struct Box<M>;
  struct Box<char> get() const { return {}; }
  static struct Box<short> s;
  using alias = struct Box<int>;
  int after = 2;
};

template <class T> struct O {
  struct Box<T>* p;
  friend struct Box<O>;
  struct N {
    struct Box<T> b;
    friend struct Box<N>;
    struct Box<T*>* q;
    friend union Cell<N>;
    struct Box<T> get() const { return {}; }
    int after = 3;
  };
  struct Box<N>* n;
  int after = 4;
};

static_assert(sizeof(O<int>::N) > 0);
int use() {
  O<int> o;
  O<int>::N n;
  M m{};
  return after0 + m.after + n.after + o.after + n.get().v + k0.v + (p0 ? 1 : 0);
}
