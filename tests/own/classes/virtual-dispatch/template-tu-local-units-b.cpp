// A unit of template-tu-local-units.run.cpp (#1155, [basic.link]/4). Both units specialize
// the same Holder template for their own unnamed-namespace Tag. The two specializations' tables
// have the same name; each is local to its unit, so neither replaces the other at link time.
namespace {
struct Tag {
  static constexpr int value = 20;
};
}
struct Base {
  virtual ~Base() {}
  virtual int get() const = 0;
};
template <class T> struct Holder : Base {
  int get() const override { return T::value; }
};
int unit_a();
int unit_b() {
  Holder<Tag> h;
  const Base& b = h;
  return b.get();
}
int main() {
  if (unit_a() != 10) return 1;
  if (unit_b() != 20) return 2;
  return 0;
}
