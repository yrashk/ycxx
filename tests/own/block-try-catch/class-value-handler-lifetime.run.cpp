// An unnamed base handler still copies its parameter before becoming active ([except.handle]).
// REQUIRES: linux
// PARITY: #1930

#include <exception>

long trace;
void record(int event) noexcept { trace = trace * 10 + event; }

struct Base {
  int value;
  Base(int v) noexcept : value(v) {}
  Base(const Base& other) noexcept : value(other.value + 1) {
    record(other.value == 7 && std::uncaught_exceptions() == 1 ? 1 : 9);
  }
  ~Base() { record(value == 8 ? 4 : 6); }
};

struct Derived : Base {
  Derived() noexcept : Base(7) {}
  ~Derived() { record(5); }
};

struct HandlerLocal {
  ~HandlerLocal() { record(3); }
};

void raise() { throw Derived{}; }

int main() {
  try {
    raise();
  } catch (Base) {
    HandlerLocal local;
    record(std::uncaught_exceptions() == 0 ? 2 : 9);
  }
  // Copy, handler body, handler local, handler parameter, and then the exception object.
  return trace == 123456 ? 0 : 1;
}
