// #2360: a lambda that returns a polymorphic class, called through a forwarding reference in a
// function template, as libycxx's error factories are, and from both arms of `if consteval`
// ([stmt.return], [dcl.init.general], [stmt.if]).
int events = 0;

struct Fault {
  int code;
  explicit Fault(int c) : code(c) { events += 1; }
  Fault(const Fault&) = delete;
  virtual ~Fault() { events += 10; }
  virtual int kind() const { return 1; }
};

struct Overrun : Fault {
  explicit Overrun(int c) : Fault(c) {}
  int kind() const override { return 2; }
};

template <class Make>
int code_of(Make&& make) {
  return static_cast<Make&&>(make)().code;
}

template <class Make>
int kind_of(Make&& make) {
  if consteval {
    return 0;
  } else {
    const auto& made = static_cast<Make&&>(make)();
    return made.kind();
  }
}

int main() {
  const int code = 7;
  if (code_of([code] { return Fault(code); }) != 7 || events != 11) return 1;
  if (kind_of([code] { return Overrun(code); }) != 2 || events != 22) return 2;
  auto make = [](int c) { return Overrun(c); };
  if (make(3).kind() != 2 || events != 23) return 3;  // destroyed at the end of the condition
  if (events != 33) return 4;
  return 0;
}
