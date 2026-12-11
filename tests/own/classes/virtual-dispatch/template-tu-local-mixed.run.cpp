// #1155 [basic.link]/4, Itanium C++ ABI §5.2.3: the peer specializes the same Holder template for
// its own unnamed-namespace Tag, so its table, RTTI and members have the same names as this
// unit's. Each unit's are local, the objects link, and each object dispatches to its own unit's.
// PEER: template-tu-local-mixed-peer.cpp
// EXIT: 0
namespace {
struct Tag {
  static constexpr int value = 10;
};
}
struct Base {
  virtual ~Base() {}
  virtual int get() const = 0;
};
template <class T> struct Holder : Base {
  int get() const override { return T::value; }
};
const Base& peer_holder();
int peer_get(const Base&);

int main() {
  Holder<Tag> h;
  const Base& mine = h;
  if (mine.get() != 10) return 1;
  if (peer_holder().get() != 20) return 2;
  if (peer_get(mine) != 10) return 3;
  if (peer_get(peer_holder()) != 20) return 4;
  return 0;
}
