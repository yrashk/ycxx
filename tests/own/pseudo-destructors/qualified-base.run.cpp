// #2121, [class.dtor]/16 and [expr.call]: qualification suppresses virtual dispatch.
// EXIT: 0
using Size = decltype(sizeof(0));
void* operator new(Size, void* address) noexcept { return address; }

int trace;

namespace Objects {
struct Base {
  int value;
  virtual ~Base() { trace = trace * 10 + value; }
};
}

struct Leading {
  int padding;
  virtual ~Leading() {}
};

struct Derived : Leading, Objects::Base {
  ~Derived() override { trace = trace * 10 + 9; }
};

struct Storage {
  alignas(Derived) unsigned char bytes[sizeof(Derived)];
};

int main() {
  Storage storage{};
  auto* object = new (storage.bytes) Derived;
  object->value = 2;
  if (static_cast<void*>(object) == static_cast<void*>(static_cast<Objects::Base*>(object))) return 3;
  object->Objects::Base::~Base();
  if (trace != 2) return 1;

  // Reuse the storage without invoking the destructor of the previous complete object.
  Objects::Base* base = new (storage.bytes) Derived;
  base->value = 3;
  base->~Base();
  return trace == 293 ? 0 : 2;
}
