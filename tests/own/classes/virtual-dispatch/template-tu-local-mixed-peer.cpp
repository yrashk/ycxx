// The peer of template-tu-local-mixed.run.cpp: the same templates, another unit-local Tag.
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
const Base& peer_holder() {
  static Holder<Tag> h;
  return h;
}
int peer_get(const Base& b) { return b.get(); }
