// The receiver is evaluated before the static call and destroyed after the
// return object is initialized. The prvalue is returned without a copy.
int events;

struct Payload {
  int value;
  explicit Payload(int n) : value(n) {}
  Payload(const Payload&) = delete;
};

struct Domain {
  Domain() { events = events * 10 + 1; }
  ~Domain() { events = events * 10 + 3; }

  static Payload make(int value) {
    events = events * 10 + 2;
    return Payload(value);
  }
};

Payload qualified() { return Domain::make(17); }
Payload through_receiver() { return Domain().make(42); }

int main() {
  const auto direct = qualified();
  if (direct.value != 17 || events != 2) return 1;
  events = 0;
  const auto received = through_receiver();
  return received.value == 42 && events == 123 ? 0 : 2;
}
