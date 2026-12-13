// [expr.delete], [class.dtor], [class.free]
extern "C" void free(void*) noexcept;
int destroyed;
int deallocated;
int evaluated;

struct Base {
  virtual ~Base() = default;
  virtual void destroy() noexcept { delete this; }
};

struct State final : Base {
  int value = 42;
  ~State() noexcept override { destroyed += value; }
  static void operator delete(void* storage) noexcept {
    ++deallocated;
    free(storage);
  }
};

Base* observe(Base* pointer) noexcept {
  ++evaluated;
  return pointer;
}

static_assert(noexcept(delete static_cast<Base*>(nullptr)));

int main() {
  Base* object = new State;
  object->destroy();
  if (destroyed != 42 || deallocated != 1) return 1;

  object = new State;
  delete observe(object);
  if (destroyed != 84 || deallocated != 2 || evaluated != 1) return 2;

  delete observe(nullptr);
  return destroyed == 84 && deallocated == 2 && evaluated == 2 ? 0 : 3;
}
