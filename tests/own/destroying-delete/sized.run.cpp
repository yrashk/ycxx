// [expr.delete], [basic.stc.dynamic.deallocation]. The size argument to a
// sized destroying deallocation function is the size of the deleted object.
// XFAIL: ycxx does not support class destroying deallocation (#293).
#include <new>

std::size_t observed_size;
int observed_value;
int destructions;

struct Message {
  int value = 57;
  char extra[7] = {};
  ~Message() { ++destructions; }

  static void operator delete(Message* p, std::destroying_delete_t, std::size_t size) noexcept {
    observed_size = size;
    if (destructions == 0) observed_value = p->value;
    p->~Message();
    ::operator delete(static_cast<void*>(p));
  }
};

int main() {
  auto* message = ::new Message;
  delete message;
  return observed_size != sizeof(Message) || observed_value != 57 || destructions != 1;
}
