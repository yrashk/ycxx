// [expr.delete], [basic.stc.dynamic.deallocation]. A destroying member wins
// overload selection and is responsible for invoking the destructor.
// XFAIL: ycxx does not support class destroying deallocation (#293).
#include <new>

int destructions;
int destroying_calls;
int ordinary_calls;
bool saw_live_object;

struct Payload {
  int value = 31;
  ~Payload() { ++destructions; }

  static void operator delete(Payload* p, std::destroying_delete_t) noexcept {
    ++destroying_calls;
    saw_live_object = destructions == 0 && p->value == 31;
    p->~Payload();
    ::operator delete(static_cast<void*>(p));
  }

  static void operator delete(void* p) noexcept {
    ++ordinary_calls;
    ::operator delete(p);
  }
};

int main() {
  auto* payload = ::new Payload;
  delete payload;
  return destroying_calls != 1 || ordinary_calls != 0 || destructions != 1 || !saw_live_object;
}
