// [temp.mem], [class.virtual]: override from a member class template defined outside its owner.
struct Base {
  virtual int read() const noexcept = 0;
  virtual ~Base() = default;
};

struct Owner {
  template<class T> class Derived;
};

template<class T> class Owner::Derived : public Base {
public:
  int read() const noexcept override { return sizeof(T) + 41; }
};

int dispatch(const Base& value) { return value.read(); }

int main() {
  Owner::Derived<char> value;
  return dispatch(value) != 42;
}
