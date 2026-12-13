// [expr.new]/30-31: defaults, deduction and constraints apply to the placement cleanup.
// REQUIRES: linux
// PARITY: #1930
using Size = decltype(sizeof(0));

int released;
struct DefaultTag {};
template<int Value> struct Tag {};
struct ConvertedTag {
  operator int() const { return 4; }
};
struct Throws {
  Throws() { throw 13; }
};

void* operator new(Size size, DefaultTag&) { return ::operator new(size); }
template<int Value = 5>
void operator delete(void* p, DefaultTag&) {
  released = Value;
  ::operator delete(p);
}

void* operator new(Size size, Tag<0>&) { return ::operator new(size); }
void* operator new(Size size, Tag<1>&) { return ::operator new(size); }
template<int Value> requires (Value > 0)
void operator delete(void* p, Tag<Value>&) {
  released = Value + 20;
  ::operator delete(p);
}
void operator delete(void* p, Tag<0>&) {
  released = 10;
  ::operator delete(p);
}

void* operator new(Size size, int) { return ::operator new(size); }
template<class T> requires (sizeof(T) > 1)
void operator delete(void* p, T tag) {
  released = tag + 30;
  ::operator delete(p);
}

template<class TagType>
int on_throw(TagType& tag) {
  released = 0;
  try {
    (void) new (tag) Throws;
  } catch (int value) {
    if (value == 13) return released;
  }
  return -1;
}

int main() {
  DefaultTag defaulted;
  Tag<0> constrained_out;
  Tag<1> deduced;
  ConvertedTag converted;
  if (on_throw(defaulted) != 5) return 1;
  if (on_throw(constrained_out) != 10) return 2;
  if (on_throw(deduced) != 21) return 3;
  if (on_throw(converted) != 34) return 4;
  return 0;
}
