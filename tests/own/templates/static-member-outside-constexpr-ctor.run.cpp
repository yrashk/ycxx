// #256: a static data member of class type with a constexpr default constructor and a mutable
// member, as `locale::id num_put<C, O>::id;` is ([locale.id]): constant-initialized
// ([basic.start.static]/2), and writable.
// EXIT: 0
struct Id {
  constexpr Id() noexcept {}
  Id(const Id&) = delete;
  unsigned long get() const { return index ? index : (index = 3); }
  mutable unsigned long index = 0;
};
template <class C, class I> struct Facet { static Id id; };
template <class C, class I> Id Facet<C, I>::id;
int main() {
  if (Facet<char, int*>::id.index != 0) return 1;
  return Facet<char, int*>::id.get() == 3 && Facet<char, int*>::id.index == 3 && Facet<int, int*>::id.index == 0 ? 0 : 2;
}
