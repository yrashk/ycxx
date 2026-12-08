// EXIT: 0
// [expr.assign], [over.assign], [class.copy.assign]/12.
int sequence = 0;

struct Base {
  int value = 0;

  virtual int operator=(int next) { return value = next; }
  virtual Base& operator=(const Base& other) {
    value = other.value;
    return *this;
  }
};

struct Derived : Base {
  int extra = 0;

  int operator=(int next) override { return value = next + 10; }
  Derived& operator=(const Base& other) override {
    value = other.value + 100;
    return *this;
  }
};

int right() {
  sequence = sequence * 10 + 1;
  return 7;
}

Base& left(Derived& object) {
  sequence = sequence * 10 + 2;
  return object;
}

int main() {
  Derived target;
  Derived source;
  source.value = 23;
  source.extra = 41;
  if ((left(target) = right()) != 17 || sequence != 12 || target.value != 17) return 1;

  Base& view = target;
  if (&(view = source) != &view || target.value != 123) return 2;

  // The implicit Derived assignment invokes Base::operator= on its Base subobject.
  target = source;
  return target.value == 23 && target.extra == 41 ? 0 : 3;
}
